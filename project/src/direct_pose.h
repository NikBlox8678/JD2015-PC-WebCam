#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <atomic>

namespace jd2015 {
inline std::atomic<float> cursor_steadiness{.7f};
struct PoseInput {
  bool seen=false;
  int width=0,height=0;
  uint64_t sequence=0;
  double time=0;
  float image[33][2]{},world[33][3]{},visibility[33]{},presence[33]{};
};
struct DirectSkeleton {
  bool tracked=false;
  std::array<std::array<float,3>,20> joints{};
  std::array<uint32_t,20> states{};
  uint32_t quality=0;
};
// Convert landmarks detected on an actual camera frame directly into Kinect
// joint coordinates. No rendered body or depth-image re-tracking is involved.
// Single-camera Z remains an estimate. Unseen legs are explicitly inferred.
class DirectPose {
 public:
  DirectSkeleton Convert(const PoseInput& input,double now,float player_height=1.45f) {
    DirectSkeleton result;
    auto visible=[&](int i,float threshold=.45f) {
      return input.visibility[i]>=threshold && input.presence[i]>=.5f &&
        std::isfinite(input.image[i][0]) && std::isfinite(input.image[i][1]) &&
        input.image[i][0]>=0 && input.image[i][0]<=1 &&
        input.image[i][1]>=0 && input.image[i][1]<=1;
    };
    if(!input.seen || !input.sequence || input.width<=0 || input.height<=0 ||
       now-input.time<0 || now-input.time>.25 || !visible(11) || !visible(12) ||
       !(visible(0,.3f) || visible(7,.3f) || visible(8,.3f))) {
      if(now-previous_time_>.3) have_previous_=false;
      return result;
    }
    if(have_previous_ && input.sequence==previous_sequence_) return previous_;
    if(!have_previous_) {
      scale_count_=scale_cursor_=history_count_=history_cursor_=0;
      speed_.fill(0);
    }
    const float dx=(input.image[11][0]-input.image[12][0])*input.width;
    const float dy=(input.image[11][1]-input.image[12][1])*input.height;
    const float shoulder_pixels=std::hypot(dx,dy);
    if(shoulder_pixels<10) {have_previous_=false;return result;}
    const float height_scale=std::clamp(player_height,1.0f,2.2f)/1.7f;
    // One scale for the entire pose, retaining the measured image positions
    // of arms/hands rather than rebuilding each limb at an assumed length.
    // Use a trimmed window rather than an instantaneous width or one initial
    // frame: both can be corrupted while the detector reacquires the person.
    scale_samples_[scale_cursor_]=shoulder_pixels;
    scale_cursor_=(scale_cursor_+1)%scale_samples_.size();
    scale_count_=std::min(scale_count_+1,scale_samples_.size());
    auto sorted=scale_samples_;
    std::sort(sorted.begin(),sorted.begin()+scale_count_);
    const size_t trim=scale_count_/5;
    float sum=0;
    for(size_t i=trim;i<scale_count_-trim;++i) sum+=sorted[i];
    const float robust_width=sum/(scale_count_-trim*2);
    const float measured_scale=.38f*height_scale/robust_width;
    if(!have_previous_) meters_per_pixel_=measured_scale;
    else meters_per_pixel_+=(measured_scale-meters_per_pixel_)*
      (1-std::exp(-float(std::clamp(input.time-previous_time_,0.0,.25))/.4f));
    const float meters_per_pixel=meters_per_pixel_;
    const float shoulder_y=(input.image[11][1]+input.image[12][1])*.5f;
    const float shoulder_z=(input.world[11][2]+input.world[12][2])*.5f;
    const float shoulder_height=(.82f+.49f)*height_scale-.85f;
    auto at=[&](int i) {
      const float depth=std::isfinite(input.world[i][2]) ?
        std::clamp((input.world[i][2]-shoulder_z)*height_scale,-.7f,.7f):0;
      // Kinect skeleton space X grows to the sensor's left; RGB X grows right.
      return std::array<float,3>{(.5f-input.image[i][0])*input.width*meters_per_pixel,
        shoulder_height+(shoulder_y-input.image[i][1])*input.height*meters_per_pixel,2.6f+depth};
    };
    auto assign=[&](int joint,int landmark) {
      result.joints[joint]=at(landmark);
      result.states[joint]=visible(landmark)?2:visible(landmark,.25f)?1:0;
    };
    auto midpoint=[&](int a,int b) {
      std::array<float,3> out{};
      for(int i=0;i<3;++i) out[i]=(result.joints[a][i]+result.joints[b][i])*.5f;
      return out;
    };
    assign(4,11);assign(5,13);assign(6,15);assign(7,15);
    assign(8,12);assign(9,14);assign(10,16);assign(11,16);
    result.joints[2]=midpoint(4,8);result.states[2]=2;
    assign(3,visible(7,.3f)?7:visible(8,.3f)?8:0);
    result.joints[3][1]+=.04f*height_scale;
    result.states[3]=2;
    const bool hips_seen=visible(23) && visible(24);
    if(hips_seen) {assign(12,23);assign(16,24);}
    else {
      result.joints[12]=result.joints[2];result.joints[16]=result.joints[2];
      result.joints[12][0]-=.12f*height_scale;result.joints[16][0]+=.12f*height_scale;
      result.joints[12][1]-=.49f*height_scale;result.joints[16][1]-=.49f*height_scale;
      result.states[12]=result.states[16]=1;
    }
    result.joints[0]=midpoint(12,16);result.states[0]=hips_seen?2:1;
    for(int i=0;i<3;++i) result.joints[1][i]=result.joints[0][i]*.8f+result.joints[2][i]*.2f;
    result.states[1]=hips_seen?2:1;
    for(int side=0;side<2;++side) {
      const int hip=side?16:12;
      const int mp[3]={side?26:25,side?28:27,side?32:31};
      const float lengths[3]={.41f,.40f,.06f};
      bool parent=hips_seen;
      for(int bone=0;bone<3;++bone) {
        const int joint=hip+bone+1;
        if(parent && visible(mp[bone])) assign(joint,mp[bone]);
        else {
          result.joints[joint]=result.joints[joint-1];
          result.joints[joint][1]-=lengths[bone]*height_scale;
          result.states[joint]=1;result.quality|=8;parent=false;
        }
      }
    }
    // Brief occlusions keep the last observed joint (explicitly inferred).
    // Never teleport a missing hand to the elbow/torso or mark it measured.
    std::array<bool,20> held{};
    for(int joint:{5,6,7,9,10,11}) {
      if(result.states[joint]==2) last_observed_[joint]=input.time;
      else if(have_previous_ && input.time-last_observed_[joint]<=.2) {
        result.joints[joint]=previous_.joints[joint];result.states[joint]=1;
        held[joint]=true;
      } else if(result.states[joint]==0) {
        result.joints[joint]=have_previous_?previous_.joints[joint]:result.joints[joint-1];
      }
    }
    for(const auto& joint:result.joints) for(float value:joint) if(!std::isfinite(value)) {
      have_previous_=false;return {};
    }
    // A causal three-frame median rejects isolated landmark jumps with one
    // capture frame of delay, instead of treating each outlier as a fast swing.
    for(int joint:{5,6,7,9,10,11}) history_[joint][history_cursor_]=result.joints[joint];
    history_cursor_=(history_cursor_+1)%3;
    history_count_=std::min<size_t>(history_count_+1,3);
    if(history_count_==3) for(int joint:{5,6,7,9,10,11}) for(int axis=0;axis<3;++axis) {
      if(held[joint]) continue;
      const float a=history_[joint][0][axis],b=history_[joint][1][axis],c=history_[joint][2][axis];
      result.joints[joint][axis]=std::max(std::min(a,b),std::min(std::max(a,b),c));
    }
    if(have_previous_ && input.sequence!=previous_sequence_) {
      const float dt=float(std::clamp(input.time-previous_time_,.001,.25));
      const float steady=std::clamp(cursor_steadiness.load(),0.0f,1.0f);
      for(int joint=0;joint<20;++joint) {
        if(held[joint]) continue;
        float distance2=0;
        for(int axis=0;axis<2;++axis) {
          const float delta=result.joints[joint][axis]-previous_.joints[joint][axis];
          distance2+=delta*delta;
        }
        const float distance=std::sqrt(distance2);
        const bool arm=(joint>=5 && joint<=7) || (joint>=9 && joint<=11);
        const float minimum_cutoff=4.0f-3.5f*steady;
        speed_[joint]+=(distance/dt-speed_[joint])*(1-std::exp(-dt/.08f));
        const float cutoff=minimum_cutoff+2.0f*std::min(speed_[joint],4.0f);
        const float alpha=arm?1-std::exp(-dt*6.2831853f*cutoff):1-std::exp(-dt/.05f);
        // Suppress millimeter-scale hand jitter, while retaining full motion
        // range and responding quickly when the player actually moves.
        const bool hold=arm && distance<(.0005f+.002f*steady);
        for(int axis=0;axis<3;++axis) {
          const float weight=arm && axis==2 ? 1-std::exp(-dt/.12f):(hold?0:alpha);
          result.joints[joint][axis]=previous_.joints[joint][axis]+weight*(result.joints[joint][axis]-previous_.joints[joint][axis]);
        }
      }
    } else if(have_previous_ && input.sequence==previous_sequence_) return previous_;
    result.tracked=true;previous_=result;previous_sequence_=input.sequence;
    previous_time_=input.time;have_previous_=true;return result;
  }
 private:
  bool have_previous_=false;
  uint64_t previous_sequence_=0;
  double previous_time_=0;
  DirectSkeleton previous_;
  float meters_per_pixel_=0;
  std::array<float,20> speed_{};
  std::array<double,20> last_observed_{};
  std::array<float,32> scale_samples_{};
  size_t scale_count_=0,scale_cursor_=0,history_count_=0,history_cursor_=0;
  std::array<std::array<std::array<float,3>,3>,20> history_{};
};
}
