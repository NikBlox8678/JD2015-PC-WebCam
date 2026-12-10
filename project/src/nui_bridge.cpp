// Console-camera bridge adapted from the working Xenia Kinect driver
// (Copyright 2026 Ben Vanik, BSD-3-Clause). Sensor frames come from the webcam.
#include "nui_bridge.h"
#include "runtime_paths.h"
#include "native_camera.h"
#include "native_tuner.h"
#include "xenia/kernel/nui/kinect_view.h"
#include "generated/default/jd2015_funcs.h"
#include "xenia/kernel/nui/kinect_camera.h"
#include "xenia/kernel/nui/body_renderer.h"
#include "xenia/kernel/nui/nui_data_store.h"
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/thread_registry.h>
#include <rex/kernel/object/kernel_thread.h>
#include <rex/ppc/call.h>
#include <rex/chrono.h>
#include "xam/xam_bodies.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <thread>

namespace {
using namespace std::chrono_literals;
using Camera=xe::kernel::nui::KinectCamera;
using Motor=xe::kernel::nui::KinectMotor;
using Store=xe::kernel::nui::NuiDataStore;
constexpr uint32_t invalid=0x80070057,failed=0x80004005,not_found=0x80070490,small=0x8007007A;
struct Frame { std::vector<uint8_t> data; uint32_t sequence=0; uint64_t time=0; bool ready=false; };
struct Bridge {
  rex::kernel::TitleRuntime* runtime=nullptr;
  PPCFunc* original_in_process=nullptr;
  PPCFunc* original_system_process=nullptr;
  PPCFunc* original_start_io=nullptr;
  PPCFunc* original_start_io_ex=nullptr;
  rex::kernel::IOverlappedDispatcher* overlapped=nullptr;
  uint8_t* base=nullptr;
  std::unique_ptr<Camera> camera;
  std::unique_ptr<Motor> motor;
  std::unique_ptr<Store> store;
  std::mutex mutex;
  std::condition_variable wake;
  std::deque<uint32_t> depth_requests,color_requests,async_requests;
  Frame depth,color;
  bool streaming=false,worker=false;
  std::atomic<bool> stopping=false,worker_running=false;
  uint32_t worker_handle=0,tilt_callback=0,identity_callback=0,init_flags=0;
  uint64_t versions[2]{};
  uint64_t session_id=0;
  std::mutex pose_mutex;
  jd2015::DirectPose direct_pose;
  uint64_t consumed_pose=0;
  std::mutex tilt_mutex;
  uint8_t color_generation=0;
  float normal[3]{}; float height=0;
  int32_t floor_accel[3]{};
  bool floor=false;
  uint32_t Read(uint32_t p) const { return *reinterpret_cast<be_u32*>(base+p); }
  uint64_t Read64(uint32_t p) const { return *reinterpret_cast<be_u64*>(base+p); }
  void Write(uint32_t p,uint32_t v) { *reinterpret_cast<be_u32*>(base+p)=v; }
  void Write64(uint32_t p,uint64_t v) { *reinterpret_cast<be_u64*>(base+p)=v; }
  uint32_t ReadDirectSkeleton(uint32_t p,uint32_t timeout_ms) {
    if(!p || !runtime->GetGuestMemory().GetWritableSpan(p,2736)) return invalid;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout_ms==0xFFFFFFFF?1000:std::min(timeout_ms,1000u));
    for(;;) {
      if(stopping || rex::kernel::KernelThread::IsStopPending()) return 0x8007048F;
      const auto input=xe::kernel::nui::KinectView::Get().ReadPose();
      {
        std::lock_guard lock(pose_mutex);
        if(input.sequence && input.sequence!=consumed_pose) {
          consumed_pose=input.sequence;
          const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
          const auto pose=direct_pose.Convert(input,now,jd2015::PlayerHeight());
          std::memset(base+p,0,2736);
          Write64(p,rex::Clock::GetGuestUptimeMillis());Write(p+8,uint32_t(input.sequence));
          auto vector=[&](uint32_t address,const std::array<float,3>& value) {
            for(int i=0;i<3;++i) Write(address+i*4,std::bit_cast<uint32_t>(value[i]));
            Write(address+12,std::bit_cast<uint32_t>(1.0f));
          };
          vector(p+16,{0,1,0});Write(p+28,std::bit_cast<uint32_t>(.85f));
          vector(p+32,{0,-1,0});Write(p+44,0);
          if(pose.tracked) {
            const uint32_t skeleton=p+48;
            Write(skeleton,2);Write(skeleton+4,0x1001);
            vector(skeleton+16,pose.joints[0]);
            for(unsigned joint=0;joint<20;++joint) {
              vector(skeleton+32+joint*16,pose.joints[joint]);
              Write(skeleton+352+joint*4,pose.states[joint]);
            }
            Write(skeleton+432,pose.quality);
          }
          xe::kernel::nui::KinectView::Get().PublishTracking(pose.tracked?1:0,
            pose.tracked?pose.states[7]:0,pose.tracked?pose.states[11]:0);
          static auto report=std::chrono::steady_clock::time_point{};
          if(std::chrono::steady_clock::now()-report>3s) {
            report=std::chrono::steady_clock::now();
            std::fprintf(stderr,"JD2015 direct camera GetNextFrame: frame=%llu person=%u left=%u right=%u handY=%.2f/%.2f\n",
              static_cast<unsigned long long>(input.sequence),pose.tracked,pose.states[7],pose.states[11],pose.joints[7][1],pose.joints[11][1]);
          }
          return 0;
        }
      }
      if(timeout_ms==0 || std::chrono::steady_clock::now()>=deadline) return 0x83010001;
      std::this_thread::sleep_for(2ms);
    }
  }
  void Callback(uint32_t request,uint32_t status,uint32_t size) {
    const uint32_t routine=Read(request+20);
    if(!routine) return;
    const auto function=runtime->FindFunction(routine);
    if(!function) throw std::runtime_error("NUI completion callback has no recompiled function");
    rex::ppc::HostToGuestCall<void>(*function,request,status,size);
  }
  void Complete(uint32_t request,const Frame& frame) {
    const uint32_t destination=Read(request+28),capacity=Read(request+32);
    auto span=destination && capacity>=frame.data.size() ?
      runtime->GetGuestMemory().GetWritableSpan(destination,uint32_t(frame.data.size())) :
      rex::Result<std::span<std::byte>>(std::unexpected(rex::Error{rex::ErrorCategory::kMemory,"short camera buffer"}));
    if(span) std::memcpy(span->data(),frame.data.data(),frame.data.size());
    Write(request+64,frame.sequence); Write64(request+72,frame.time);
    base[request+44]=color_generation;
    if(frame.sequence<=3 || !(frame.sequence%300))
      std::fprintf(stderr,"JD2015 delivered stream=%u frame=%u bytes=%zu status=%08X\n",Read(request+24),frame.sequence,frame.data.size(),span?0:0xC0000023);
    Callback(request,span ? 0 : 0xC0000023,span ? uint32_t(frame.data.size()) : 0);
  }
  void Run() {
    worker_running=true;
    struct End { std::atomic<bool>& flag; ~End(){flag=false;} } end{worker_running};
    while(!stopping && !rex::kernel::KernelThread::IsStopPending()) {
      PollNativeTunerInput();
      uint32_t d=0,c=0; Frame df,cf; std::deque<uint32_t> async;
      {
        std::unique_lock lock(mutex);
        wake.wait_for(lock,5ms,[&]{return stopping || !async_requests.empty() ||
          (depth.ready && !depth_requests.empty()) || (color.ready && !color_requests.empty());});
        if(stopping) break;
        async.swap(async_requests);
        if(depth.ready && !depth_requests.empty()) {d=depth_requests.front();depth_requests.pop_front();df=depth;depth.ready=false;}
        if(color.ready && !color_requests.empty()) {c=color_requests.front();color_requests.pop_front();cf=color;color.ready=false;}
      }
      for(const auto request:async) {
        if(Read(request)==0x23) base[request+24]=++color_generation;
        Callback(request,0,0);
      }
      if(d) Complete(d,df);
      if(c) Complete(c,cf);
    }
  }
  bool StartWorker() {
    if(worker) return true;
    auto thread=std::make_unique<rex::kernel::KernelThread>(*runtime,64*1024,0,[this]{Run();return 0;});
    thread->SetName("Webcam Kinect");
    const auto launched=runtime->GetThreadRegistry().Launch(std::move(thread));
    if(!launched) return false;
    worker_handle=*launched; worker=true; return true;
  }
  void OnDepth(const uint8_t* packed,size_t size,uint32_t) {
    if(size!=Camera::kDepthFrameBytes || stopping) return;
    std::vector<uint16_t> raw(Camera::kDepthWidth*Camera::kDepthHeight);
    xe::kernel::nui::UnpackKinectDepth(packed,raw.data());
    Frame frame; frame.data.resize(raw.size()*2);
    for(size_t i=0;i<raw.size();++i) {frame.data[i*2]=uint8_t(raw[i]>>8);frame.data[i*2+1]=uint8_t(raw[i]);}
    std::lock_guard lock(mutex);
    frame.sequence=depth.sequence+1; frame.ready=true;
    frame.time=std::max<uint64_t>(rex::Clock::GetGuestUptimeMillis(),1);
    depth=std::move(frame);wake.notify_all();
  }
  void OnColor(const uint8_t* data,size_t size,uint32_t) {
    if(stopping || size!=Camera::kColorFrameBytes) return;
    std::lock_guard lock(mutex);
    color.data.assign(data,data+size); ++color.sequence; color.ready=true;
    color.time=std::max<uint64_t>(rex::Clock::GetGuestUptimeMillis(),1);
    wake.notify_all();
  }
  uint32_t Request(uint32_t p) {
    if(!p) return 0xC000000D;
    if(stopping) return 0xC000009D;
    const uint32_t code=Read(p);
    static std::atomic<unsigned> logged[256]{};
    if(code<256 && logged[code]++<2) {
      std::fprintf(stderr,"JD2015 PsCam request %02X at %08X:",code,p);
      for(unsigned offset=0;offset<64;offset+=4) std::fprintf(stderr," %08X",Read(p+offset));
      std::fprintf(stderr,"\n");
    }
    switch(code) {
      case 0: Write(p+4,camera ? (streaming?2:4):0);return 0;
      case 5: {
        if(!camera) return 0xC000009D;
        const auto stream=Read(p+24);
        if(stream!=2 && stream!=4) return 0xC000000D;
        if(!streaming) {
          // Camera::Start only starts host capture. The callbacks never touch guest memory.
          if(!camera->Start([this](auto d,auto n,auto t){OnDepth(d,n,t);},
                            [this](auto d,auto n,auto t){OnColor(d,n,t);})) return 0xC000009D;
          streaming=true;
        }
        std::lock_guard lock(mutex);
        if(!StartWorker()) return 0xC0000001;
        (stream==4 ? depth_requests : color_requests).push_back(p);wake.notify_all();return 0x103;
      }
      case 0x18: {
        if(!Read(p+8)) return 0xC000000D;
        auto* table=reinterpret_cast<be_u16*>(base+Read(p+8));
        for(uint32_t i=0;i<std::min(Read(p+12),8192u);++i) table[i]=xe::kernel::nui::KinectRawDepthToMillimeters(i);
        return 0;
      }
      case 0x19: for(unsigned i=0;i<14;++i) Write(p+4+i*4,i==8?33333:0);return 0;
      case 0xD:
        // Expose the legacy calibration format implemented below, not the
        // newer sensor firmware's packed polynomial format (request 0x0E).
        Write(p+4,0x04000000);return 0;
      case 0xB: {
        if(!camera) return 0xC000009D;
        // Layout consumed by this title's legacy calibration reader: two
        // groups of six doubles, a baseline, then a 2048-entry correction LUT.
        // Color is already registered to the virtual depth camera. Both use
        // the exact projection of BodyRenderer, with no lens distortion or
        // extra disparity correction. This is virtual calibration, not copied
        // factory calibration from a physical Kinect.
        std::memset(base+p+4,0,4212);
        using Renderer=xe::kernel::nui::BodyRenderer;
        const double intrinsics[6]={Renderer::kFocalLength,Renderer::kFocalLength,
          Renderer::kCenterX,Renderer::kCenterY,0,0};
        for(unsigned group=0;group<2;++group) for(unsigned i=0;i<6;++i)
          Write64(p+8+(group*6+i)*8,std::bit_cast<uint64_t>(intrinsics[i]));
        return 0;
      }
      case 0x21:
        // Configuration toggle with no result payload in this title. The
        // virtual camera has no hardware filter to configure.
        return camera?0:0xC000009D;
      case 0x24:
        Write(p+28,0x8000000F);Write(p+32,2);
        for(unsigned i=9;i<24;++i) Write(p+i*4,i==15 || i==16 ? 0x1999 : i==17 || i==18 ? 0xCCCC : i>=19 && i<23 ? 0x10000:0);
        return 0;
      // The title sends 0x1B before configuring/queuing streams. Its only
      // consumed result is the completion status; it supplies no output buffer.
      // Acknowledge configuration only for a camera that actually opened.
      case 0x1B:
        if(!camera) return 0xC000009D;
        [[fallthrough]];
      case 0xF: case 0x23: {
        if(!Read(p+20)) return 0;
        std::lock_guard lock(mutex);
        if(!StartWorker()) return 0xC0000001;
        async_requests.push_back(p);wake.notify_all();return 0x103;
      }
      default: return 0xC00000BB; // Explicitly unsupported, never fake a successful request.
    }
  }
};
std::unique_ptr<Bridge> bridge;

PPCFunc* Original(std::string_view name) {
  if(!bridge) return nullptr;
  if(name=="__imp__XMsgInProcessCall") return bridge->original_in_process;
  if(name=="__imp__XMsgSystemProcessCall") return bridge->original_system_process;
  if(name=="__imp__XMsgStartIORequest") return bridge->original_start_io;
  if(name=="__imp__XMsgStartIORequestEx") return bridge->original_start_io_ex;
  return nullptr;
}
std::optional<uint32_t> Message(uint32_t message,uint32_t p,uint32_t) {
  if(!bridge) return std::nullopt;
  auto& b=*bridge;
  switch(message) {
    case 0x2B003:
      if(!p || b.Read64(p)!=5 || (b.Read(p+16)&0x80000000)) return invalid;
      b.versions[0]=b.Read64(p);b.versions[1]=b.Read64(p+8);b.init_flags=b.Read(p+16);return 0;
    case 0x2B004: b.versions[0]=b.versions[1]=0;b.init_flags=0;b.tilt_callback=0;return 0;
    case 0x2C009: if(!p) return invalid;b.identity_callback=b.Read(p);return 0;
    case 0x2B002: {
      // The native GetNextFrame hook below supplies actual webcam landmarks
      // directly. The console's depth-only frame notification is not consumed.
      return 0;
#if 0
      static auto report=std::chrono::steady_clock::time_point{};
      const auto now=std::chrono::steady_clock::now();
      if(p && now-report>5s) {
        report=now;unsigned tracked=0,left=0,right=0;
        for(unsigned i=0;i<6;++i) {
          const auto skeleton=p+48+i*448;
          if(b.Read(skeleton)==2) {
            ++tracked;left=std::max(left,b.Read(skeleton+352+7*4));right=std::max(right,b.Read(skeleton+352+11*4));
          }
        }
        std::fprintf(stderr,"JD2015 game tracks %u players; hands L=%u R=%u\n",tracked,left,right);
        xe::kernel::nui::KinectView::Get().PublishTracking(tracked,left,right);
      }
      return 0;
#endif
    }
    case 0x2C00C: {
      if(!p) return invalid;
      const auto op=b.Read(p);
      if(op==2) return not_found; // Use the title's own tuning defaults.
      if(op>1 || !b.Read(p+28)) return invalid;
      const auto from=b.Read(p+16),size=b.Read(p+20),to=b.Read(p+24),out=b.Read(p+28);
      if(size && !from) return invalid;
      const auto capacity=b.Read(out);b.Write(out,size);
      if(!to) return 0;
      if(capacity<size) return small;
      // The local identity store contains plain data rather than console-bound ciphertext.
      std::memmove(b.base+to,b.base+from,size);return 0;
    }
    case 0x2A004:case 0x2A005:case 0x2A006:case 0x2A007:case 0x2A008:case 0x2A009: {
      if(!p) return invalid;
      const bool named=message<=0x2A006;
      const auto kind=named?Store::Kind::kNamed:Store::Kind::kProfileCache;
      const uint64_t key_value=b.Read64(p);
      if(named && !(key_value>>32)) return invalid;
      const std::string key=named?std::string(reinterpret_cast<const char*>(b.base+(key_value>>32))):Store::ProfileKey(key_value);
      switch((message-0x2A004)%3) {
        case 0: {
          const auto data=b.Read(p+16),size=b.Read(p+20);
          if(size && !data) return invalid;
          return b.store->Write(kind,key,b.Read64(p+8),data?b.base+data:nullptr,size)?0:failed;
        }
        case 1: {
          uint64_t version=0;std::vector<uint8_t> data;
          b.store->Read(kind,key,version,data);
          if(const auto v=uint32_t(b.Read64(p+8))) b.Write64(v,version);
          const auto size_ptr=b.Read(p+20);if(!size_ptr) return invalid;
          const auto capacity=b.Read(size_ptr);b.Write(size_ptr,uint32_t(data.size()));
          if(const auto target=b.Read(p+16)) {
            if(capacity<data.size()) return small;
            if(!data.empty()) std::memcpy(b.base+target,data.data(),data.size());
          }
          return 0;
        }
        default: b.store->Delete(kind,key);return 0;
      }
    }
    default:return std::nullopt;
  }
}
void Dispatch(PPCContext& ctx,uint8_t* base,std::string_view original_name) {
  if(ctx.r3.u32==0xFE) if(const auto result=Message(ctx.r4.u32,ctx.r5.u32,ctx.r6.u32)) {ctx.r3.u64=*result;return;}
  if(auto* original=Original(original_name)) {original(ctx,base);return;}
  throw std::runtime_error("Pinned ReXGlue XAM forwarding interface is unavailable");
}
void DispatchIO(PPCContext& ctx,uint8_t* base,std::string_view original_name) {
  if(bridge && ctx.r3.u32==0xFE) {
    if(const auto result=Message(ctx.r4.u32,ctx.r6.u32,ctx.r7.u32)) {
      uint32_t status=*result;
      if(ctx.r5.u32) {
        bridge->overlapped->Complete(ctx.r5.u32,{.result=status});
        status=997; // ERROR_IO_PENDING, exactly as the SDK's XMsg handler.
      }
      if(status==0 || status==997)
        bridge->runtime->GetThreadRegistry().GetCallingThread()->SetLastError(0);
      ctx.r3.u64=status;
      return;
    }
  }
  if(auto* original=Original(original_name)) {original(ctx,base);return;}
  throw std::runtime_error("Pinned ReXGlue async XAM forwarding interface is unavailable");
}
}

bool StartNativeNui(rex::kernel::TitleRuntime& runtime,rex::IInterfaceFactory& controls) {
  StopNativeNui();ReleaseNativeNui();bridge=std::make_unique<Bridge>();
  bridge->runtime=&runtime;bridge->base=runtime.GetMembase().GetBase();
  std::random_device entropy;
  do {bridge->session_id=(uint64_t(entropy())<<32)|entropy();} while(!bridge->session_id);
  if(auto* exports=controls.Get<rex::xam::IXAMExports>()) {
    for(const auto& body:exports->GetBodies()) {
      if(body.name=="__imp__XMsgInProcessCall") bridge->original_in_process=body.function;
      if(body.name=="__imp__XMsgSystemProcessCall") bridge->original_system_process=body.function;
      if(body.name=="__imp__XMsgStartIORequest") bridge->original_start_io=body.function;
      if(body.name=="__imp__XMsgStartIORequestEx") bridge->original_start_io_ex=body.function;
    }
  }
  bridge->overlapped=controls.Get<rex::kernel::IOverlappedDispatcher>();
  if(!bridge->original_in_process || !bridge->original_system_process ||
     !bridge->original_start_io || !bridge->original_start_io_ex || !bridge->overlapped) {
    std::fprintf(stderr,"JD2015 cannot find the pinned SDK's original XAM message handlers\n");return false;
  }
  bridge->store=std::make_unique<Store>(jd2015::StateRoot()/"nui");
  bridge->camera=OpenNativeCamera();
  if(bridge->camera) bridge->motor=Motor::CreateSimulated();
  return bridge->camera!=nullptr;
}
void StopNativeNui() {
  if(!bridge) return;
  bridge->stopping=true;bridge->wake.notify_all();
  if(bridge->camera) bridge->camera->Stop();
  if(bridge->worker_handle) {
    auto thread=bridge->runtime->GetThreadRegistry().FindByHandle(bridge->worker_handle);
    if(thread) {
      thread->RequestStop();
      if(thread->GetThread() && rex::platform::Wait(thread->GetThread(),false,2000ms)!=rex::platform::WaitResult::kSuccess) {
        // The runtime will stop/join its registered workers before freeing guest
        // memory. Retain the capture state until then rather than free it early.
        std::fprintf(stderr,"JD2015 camera worker has not joined; retaining its state until process exit\n");
        return;
      }
    }
  }
}
void ReleaseNativeNui() {bridge.reset();}
REX_HOOK_RAW(__imp__PsCamDeviceRequest) {
  static std::atomic<unsigned> logged=0;
  if(bridge && logged++<8) std::fprintf(stderr,"JD2015 PsCam call-site=%08X code=%X\n",bridge->Read(ctx.r1.u32+104),bridge->Read(ctx.r3.u32));
  ctx.r3.u64=bridge?bridge->Request(ctx.r3.u32):0xC000009D;
}
// Verified in this exact XEX: timeout in r3, 2736-byte skeleton output in r4.
// The original routine dequeues the console depth tracker. Bypass that second
// tracking pass, keeping the game's own cursor/scoring consumers unchanged.
REX_HOOK_RAW(sub_82AE49C0) {
  ctx.r3.u64=bridge?bridge->ReadDirectSkeleton(ctx.r4.u32,ctx.r3.u32):0x8007048F;
}
REX_HOOK_RAW(__imp__XMsgInProcessCall) {Dispatch(ctx,base,"__imp__XMsgInProcessCall");}
REX_HOOK_RAW(__imp__XamShowNuiTroubleshooterUI) {ctx.r3.u64=ShowNativeTuner()?0:0x80004005;}
REX_HOOK_RAW(__imp__XMsgSystemProcessCall) {Dispatch(ctx,base,"__imp__XMsgSystemProcessCall");}
REX_HOOK_RAW(__imp__XMsgStartIORequest) {DispatchIO(ctx,base,"__imp__XMsgStartIORequest");}
REX_HOOK_RAW(__imp__XMsgStartIORequestEx) {DispatchIO(ctx,base,"__imp__XMsgStartIORequestEx");}
REX_HOOK_RAW(__imp__XamNuiGetDeviceStatus) {
  if(!ctx.r3.u32) {ctx.r3.u64=invalid;return;}
  auto* out=reinterpret_cast<be_u32*>(base+ctx.r3.u32);
  for(int i=0;i<4;++i) out[i]=0;
  const bool available=bridge && bridge->camera;
  out[3]=available?3:0;ctx.r3.u64=available?0:0xC0050006;
}
// This identifies this local sensor session; it does not enroll or sign in a user.
REX_HOOK_RAW(__imp__XamNuiIdentityGetSessionId) {ctx.r3.u64=bridge?bridge->session_id:0;}
REX_HOOK_RAW(__imp__XamNuiCameraTiltSetCallback) {if(bridge) bridge->tilt_callback=ctx.r3.u32;ctx.r3.u64=0;}

REX_HOOK_RAW(__imp__XamNuiCameraTiltGetStatus) {
  const uint32_t p=ctx.r3.u32;
  if(!p || REX_LOAD_U32(p)<0x50) {ctx.r3.u64=invalid;return;}
  if(!bridge || !bridge->motor) {ctx.r3.u64=0x8007048F;return;}
  Motor::State state;
  if(!bridge->motor->GetState(state)) {ctx.r3.u64=failed;return;}
  std::lock_guard lock(bridge->tilt_mutex);
  std::memset(base+p+8,0,0x48);
  for(int i=0;i<3;++i) REX_STORE_U32(p+0x20+i*4,uint32_t(state.accel[i]));
  REX_STORE_U32(p+0x2C,state.status==Motor::TiltStatus::kMoving?1:state.status==Motor::TiltStatus::kAtLimit?4:0);
  if(bridge->floor) {
    for(int i=0;i<3;++i) {
      REX_STORE_U32(p+0x30+i*4,std::bit_cast<uint32_t>(bridge->normal[i]));
      REX_STORE_U32(p+0x44+i*4,uint32_t(bridge->floor_accel[i]));
    }
    REX_STORE_U32(p+0x3C,std::bit_cast<uint32_t>(bridge->height));
  }
  ctx.r3.u64=0;
}
REX_HOOK_RAW(__imp__XamNuiCameraElevationSetAngle) {
  ctx.r3.u64=bridge && bridge->motor ? (bridge->motor->SetTilt(ctx.r3.s32)?0:failed):0x8007048F;
}
REX_HOOK_RAW(__imp__XamNuiCameraElevationGetAngle) {
  Motor::State state;
  if(!bridge || !bridge->motor || !bridge->motor->GetState(state)) {ctx.r3.u64=0x8007048F;return;}
  if(ctx.r3.u32) REX_STORE_U32(ctx.r3.u32,uint32_t(std::lround(std::atan2(double(state.accel[2]),double(state.accel[1]))*180.0/3.141592653589793)));
  if(ctx.r4.u32) REX_STORE_U32(ctx.r4.u32,0);
  ctx.r3.u64=0;
}
REX_HOOK_RAW(__imp__XamNuiCameraElevationStopMovement) {
  Motor::State state;
  if(!bridge || !bridge->motor || !bridge->motor->GetState(state)) {ctx.r3.u64=0x8007048F;return;}
  ctx.r3.u64=bridge->motor->SetTilt(int(std::lround(state.tilt_half_degrees*0.5)))?0:failed;
}
REX_HOOK_RAW(__imp__XamNuiCameraRememberFloor) {
  if(!bridge || !bridge->motor) {ctx.r3.u64=0x8007048F;return;}
  const float normal[3]={std::bit_cast<float>(uint32_t(ctx.r3.u64>>32)),std::bit_cast<float>(ctx.r3.u32),std::bit_cast<float>(uint32_t(ctx.r4.u64>>32))};
  const float distance=std::bit_cast<float>(ctx.r4.u32);
  const float length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
  if(!(distance>0 && distance<10000) || !std::isfinite(length) || std::abs(length-1)>0.1f) {ctx.r3.u64=invalid;return;}
  Motor::State state;
  if(!bridge->motor->GetState(state)) {ctx.r3.u64=failed;return;}
  std::lock_guard lock(bridge->tilt_mutex);
  bridge->floor=true;bridge->height=distance;
  for(int i=0;i<3;++i) {bridge->normal[i]=normal[i];bridge->floor_accel[i]=state.accel[i];}
  ctx.r3.u64=0;
}
REX_HOOK_RAW(__imp__XamNuiCameraTiltReportStatus) {ctx.r3.u64=0;}
