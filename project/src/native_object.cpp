// Guest-created object support for Kinect image streams. The guest factory's
// allocation, close, deletion and free procedures run as recompiled code.
#include <rex/ppc/hook.h>
#include <rex/ppc/call.h>
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/thread_state.h>
#include <rex/kernel/thread_registry.h>
#include <rex/kernel/object/object_table.h>
#include <rex/kernel/object/xam_object.h>
#include <rex/kernel/types/io.h>
#include <rex/kernel/types/thread.h>
#include <cstdio>
#include <mutex>
#include <optional>
#include <type_traits>
#include <windows.h>

namespace {
using namespace rex::kernel;
constexpr uint32_t bad=0xC000000D,no_memory=0xC000009A,unsupported=0xC00000BB;
class NativeObject final : public IXAMObject {
 public:
  static constexpr uint32_t kTag=0x4E55494F;
  TitleRuntime* runtime;
  uint32_t type,body;
  bool armed=false;
  std::mutex event_mutex;
  std::unique_ptr<EventObject> event;
  NativeObject(TitleRuntime* r,uint32_t t,uint32_t b):runtime(r),type(t),body(b) {}
  uint32_t GetTag() const override {return kTag;}
  uint32_t Read(uint32_t p) const {
    return *runtime->GetMembase().TranslateVirtual<be_u32*>(p);
  }
  EventObject* GetEvent() {
    std::lock_guard lock(event_mutex);
    if(!event) {
      const auto* header=runtime->GetMembase().TranslateVirtual<X_DISPATCH_HEADER*>(body);
      if(header->type>1) return nullptr;
      event=std::make_unique<EventObject>(*header);
    }
    return event.get();
  }
  void InitializeEvent(uint32_t type,uint32_t initial) {
    std::lock_guard lock(event_mutex);
    auto* header=runtime->GetMembase().TranslateVirtual<X_KEVENT*>(body);
    std::memset(header,0,sizeof(*header));header->header.type=uint8_t(type);header->header.signal_state=initial;
    auto* links=runtime->GetMembase().TranslateVirtual<be_u32*>(body+8);
    links[0]=body+8;links[1]=body+8;
    if(!event) event=std::make_unique<EventObject>(type==0,initial!=0);
    else {
      if(event->manual_reset!=(type==0)) {
        event->manual_reset=type==0;
        event->event.Replace(type==0?rex::platform::Event::CreateManualResetEvent(initial!=0):rex::platform::Event::CreateAutoResetEvent(initial!=0));
      } else initial?event->Set():event->Reset();
    }
  }
  template<typename... Args> void Call(uint32_t address,Args... args) {
    if(!address) return;
    auto function=runtime->FindFunction(address);
    if(!function) throw std::runtime_error("Guest object procedure has no recompiled function");
    rex::ppc::HostToGuestCall<void>(*function,args...);
  }
  ~NativeObject() override {
    // During title teardown no guest stack is bound; its pool is reclaimed by
    // the runtime. Normal reference-counted destruction runs both procedures.
    if(!rex::kernel::ThreadState::Get() || KernelThread::IsStopPending()) return;
    try {
      if(armed) Call(Read(type+12),body);
      Call(Read(type+4),body-uint32_t(sizeof(X_OBJECT_HEADER)));
    } catch(...) {
      std::fprintf(stderr,"JD2015 guest object %08X cleanup interrupted\n",body);
    }
  }
};
uint32_t Create(MappedVoid type_ptr,MappedVoid attributes,uint32_t size,MappedU32 out) {
  if(!type_ptr || !out || size>16*1024*1024) return bad;
  *out=0;
  auto* runtime=GetProcessRuntime();
  if(!runtime) return bad;
  auto base=runtime->GetMembase();
  auto read=[&](uint32_t p){return uint32_t(*base.TranslateVirtual<be_u32*>(p));};
  const auto type=type_ptr.GetGuestAddress();
  const auto attr=attributes.GetGuestAddress();
  if(attr && read(attr+4)) return unsupported; // Named objects need directory semantics.
  const uint32_t flags=attr?read(attr+8):0;
  const uint32_t pool=(flags&0x1000)?1:(flags&0x2000)?2:KernelThread::GetCallingThread()->IsGuestThread()?1:2;
  auto allocate=runtime->FindFunction(read(type));
  if(!allocate) return unsupported;
  const auto allocation=rex::ppc::HostToGuestCall<uint32_t>(*allocate,size+uint32_t(sizeof(X_OBJECT_HEADER)),read(type+24),pool);
  if(!allocation) return no_memory;
  const auto body=allocation+uint32_t(sizeof(X_OBJECT_HEADER));
  auto* header=base.TranslateVirtual<X_OBJECT_HEADER*>(allocation);
  std::memset(header,0,sizeof(*header));header->pointer_count=1;header->object_type_ptr=type;header->flags=pool==1?0x10:0;
  auto object=std::make_unique<NativeObject>(runtime,type,body);
  auto* native=object.get();
  auto& table=runtime->GetObjectTable();
  auto added=table.AddXAMObject(std::move(object),AddOptions{.block={body,false,nullptr}});
  if(!added) return no_memory;
  auto pin=table.Get(*added);
  if(!table.Reference(pin)) {(void)table.Close(*added);return no_memory;}
  native->armed=true;
  (void)table.Close(*added); // Only the creation pointer reference remains.
  *out=body;
  std::fprintf(stderr,"JD2015 ObCreateObject type=%08X body=%08X size=%u\n",type,body,size);
  return 0;
}
uint32_t Insert(uint32_t body,MappedVoid attributes,uint32_t bias,MappedU32 out) {
  if(!body || !out || bias>0x10000) return bad;
  *out=0;
  auto* runtime=GetProcessRuntime();if(!runtime) return bad;
  auto& table=runtime->GetObjectTable();
  auto object=table.GetByAddress(body);if(!object) return bad;
  if(attributes) {
    auto* attr=attributes.As<X_OBJECT_ATTRIBUTES*>();
    if(attr->name_ptr) return unsupported;
  }
  const auto handle=table.Open(object);if(!handle) return no_memory;
  for(uint32_t i=0;i<bias;++i) if(!table.Reference(object)) {(void)table.Close(*handle);return no_memory;}
  // Transfer the creation pointer reference to the new handle.
  if(!table.Dereference(object)) {(void)table.Close(*handle);return bad;}
  auto* header=runtime->GetMembase().TranslateVirtual<X_OBJECT_HEADER*>(body-sizeof(X_OBJECT_HEADER));
  header->handle_count=uint32_t(header->handle_count)+1;
  header->pointer_count=uint32_t(header->handle_count)+bias;
  *out=*handle;return 0;
}
uint32_t Close(uint32_t handle) {
  auto* runtime=GetProcessRuntime();if(!runtime) return bad;
  auto& table=runtime->GetObjectTable();
  auto object=table.Get<NativeObject>(handle);
  if(!object) {auto result=table.Close(handle);return result?0:uint32_t(result.error().code);}
  auto* header=runtime->GetMembase().TranslateVirtual<X_OBJECT_HEADER*>(object->body-sizeof(X_OBJECT_HEADER));
  const uint32_t count=header->handle_count;
  auto result=table.Close(handle);if(!result) return uint32_t(result.error().code);
  header->handle_count=count?count-1:0;
  object->Call(object->Read(object->type+8),object->body,count);
  return 0;
}

void Original(PPCContext& ctx,uint8_t* base,const char* name) {
  auto* function=reinterpret_cast<PPCFunc*>(GetProcAddress(GetModuleHandleW(L"rexkernel.dll"),name));
  if(!function) throw std::runtime_error("Original ReXGlue kernel export is unavailable");
  function(ctx,base);
}
NativeObject* AsNative(const ObjectPin& pin) {
  if(!pin) return nullptr;
  auto* xam=std::get_if<XAMObject>(&pin.GetData());
  return xam && xam->body && xam->body->GetTag()==NativeObject::kTag?static_cast<NativeObject*>(xam->body.get()):nullptr;
}
std::optional<uint32_t> WaitObjects(uint32_t count,const uint32_t* values,bool addresses,
                                  bool all,bool alertable,uint64_t* ticks) {
  auto* runtime=GetProcessRuntime();if(!runtime || !count || count>64) return bad;
  auto& table=runtime->GetObjectTable();
  std::vector<ObjectPin> objects;std::vector<ThreadPin> threads;
  bool has_native=false;
  for(unsigned i=0;i<count;++i) {
    auto object=addresses?table.ResolveObject(values[i],-1):table.Get(values[i]);
    if(!object) return 0xC0000008;
    has_native|=AsNative(object)!=nullptr;objects.push_back(std::move(object));
  }
  if(!has_native) return std::nullopt;
  std::vector<rex::platform::WaitHandle*> handles;std::vector<unsigned> indices;
  for(unsigned i=0;i<count;++i) {
    auto* native=AsNative(objects[i]);rex::platform::WaitHandle* handle=nullptr;
    if(native) {auto* event=native->GetEvent();if(!event) return unsupported;handle=event->event.get();}
    else if(auto* ref=std::get_if<ThreadRef>(&objects[i].GetData())) {
      auto thread=runtime->GetThreadRegistry().Find(ref->thread_id);
      handle=thread?thread->GetThread():nullptr;threads.push_back(std::move(thread));
    } else handle=std::visit([](auto& object)->rex::platform::WaitHandle* {
      using T=std::decay_t<decltype(object)>;
      if constexpr(std::is_same_v<T,EventObject>) return object.event.get();
      else if constexpr(std::is_same_v<T,SemaphoreObject>) return object.semaphore.get();
      else if constexpr(std::is_same_v<T,MutantObject>) return object.mutant.get();
      else if constexpr(std::is_same_v<T,TimerObject>) return object.timer.get();
      else if constexpr(std::is_same_v<T,NotifyListenerObject>) return object.wait_handle.get();
      else if constexpr(std::is_same_v<T,FileObject>) return object.async_event.get();
      else return nullptr;
    },objects[i].GetData());
    if(!handle) {if(!all) return i;continue;}
    handles.push_back(handle);indices.push_back(i);
  }
  if(handles.empty()) return 0;
  const auto timeout=ticks?TimeoutFromTicks(int64_t(*ticks)):std::chrono::milliseconds::max();
  const bool infinite=timeout==std::chrono::milliseconds::max();
  const auto started=std::chrono::steady_clock::now();
  auto* calling=KernelThread::GetCallingThread();
  while(true) {
    KernelThread::CheckStop();
    if(alertable && calling->HasPendingAPCs()) {calling->DeliverAPCs();return 0xC0;}
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started);
    const auto left=infinite?std::chrono::milliseconds(10):std::clamp(timeout-elapsed,std::chrono::milliseconds(0),std::chrono::milliseconds(10));
    const auto result=rex::platform::WaitMultiple(handles.data(),handles.size(),all,false,left);
    KernelThread::CheckStop();
    if(result.first==rex::platform::WaitResult::kSuccess || result.first==rex::platform::WaitResult::kAbandoned) {
      const unsigned which=indices[result.second];bool abandoned=result.first==rex::platform::WaitResult::kAbandoned;
      for(unsigned i=0;i<handles.size();++i) if(all || i==result.second)
        if(auto* mutant=std::get_if<MutantObject>(&objects[indices[i]].GetData())) abandoned|=mutant->OnAcquired(handles[i]);
      return abandoned?0x80+which:all?0:which;
    }
    if(result.first==rex::platform::WaitResult::kFailed) return 0xC0000008;
    if(!infinite && std::chrono::steady_clock::now()-started>=timeout) return 0x102;
  }
}
void WaitSingle(PPCContext& ctx,uint8_t* base,bool address,const char* original) {
  const uint32_t value=ctx.r3.u32;
  const uint32_t timeout_ptr=address?ctx.r7.u32:ctx.r6.u32;
  uint64_t timeout=timeout_ptr?uint64_t(*reinterpret_cast<be_u64*>(base+timeout_ptr)):0;
  auto result=WaitObjects(1,&value,address,false,address?ctx.r6.u32!=0:ctx.r5.u32!=0,timeout_ptr?&timeout:nullptr);
  if(result) ctx.r3.u64=*result;else Original(ctx,base,original);
}
void WaitMany(PPCContext& ctx,uint8_t* base,bool address,const char* original) {
  if(!ctx.r4.u32 || !ctx.r3.u32 || ctx.r3.u32>64) {ctx.r3.u64=bad;return;}
  std::vector<uint32_t> values;auto* input=reinterpret_cast<be_u32*>(base+ctx.r4.u32);
  for(unsigned i=0;i<ctx.r3.u32;++i) values.push_back(input[i]);
  const uint32_t timeout_ptr=address?ctx.r9.u32:ctx.r8.u32;
  uint64_t timeout=timeout_ptr?uint64_t(*reinterpret_cast<be_u64*>(base+timeout_ptr)):0;
  auto result=WaitObjects(uint32_t(values.size()),values.data(),address,ctx.r5.u32!=0,address?ctx.r8.u32!=0:ctx.r7.u32!=0,timeout_ptr?&timeout:nullptr);
  if(result) ctx.r3.u64=*result;else Original(ctx,base,original);
}
}
REX_EXPORT(__imp__ObCreateObject,Create)
REX_EXPORT(__imp__ObInsertObject,Insert)
REX_EXPORT(__imp__NtClose,Close)
REX_HOOK_RAW(__imp__KeInitializeEvent) {
  auto* runtime=GetProcessRuntime();auto pin=runtime->GetObjectTable().GetByAddress(ctx.r3.u32);
  if(auto* native=AsNative(pin)) {native->InitializeEvent(ctx.r4.u32,ctx.r5.u32);return;}
  Original(ctx,base,"__imp__KeInitializeEvent");
}
REX_HOOK_RAW(__imp__KeSetEvent) {
  auto* runtime=GetProcessRuntime();auto pin=runtime->GetObjectTable().GetByAddress(ctx.r3.u32);
  if(auto* native=AsNative(pin)) {auto* event=native->GetEvent();ctx.r3.u64=event?event->Set():0;return;}
  Original(ctx,base,"__imp__KeSetEvent");
}
REX_HOOK_RAW(__imp__KeResetEvent) {
  auto* runtime=GetProcessRuntime();auto pin=runtime->GetObjectTable().GetByAddress(ctx.r3.u32);
  if(auto* native=AsNative(pin)) {auto* event=native->GetEvent();ctx.r3.u64=event?event->Reset():0;return;}
  Original(ctx,base,"__imp__KeResetEvent");
}
REX_HOOK_RAW(__imp__KeWaitForSingleObject) {WaitSingle(ctx,base,true,"__imp__KeWaitForSingleObject");}
REX_HOOK_RAW(__imp__NtWaitForSingleObjectEx) {WaitSingle(ctx,base,false,"__imp__NtWaitForSingleObjectEx");}
REX_HOOK_RAW(__imp__KeWaitForMultipleObjects) {WaitMany(ctx,base,true,"__imp__KeWaitForMultipleObjects");}
REX_HOOK_RAW(__imp__NtWaitForMultipleObjectsEx) {WaitMany(ctx,base,false,"__imp__NtWaitForMultipleObjectsEx");}
