#include "direct_pose.h"
#include <cstdio>
#include <limits>
#include <stdexcept>

void require(bool result,const char* message) {if(!result) throw std::runtime_error(message);}
jd2015::PoseInput fixture() {
  jd2015::PoseInput input;
  input.seen=true;input.width=640;input.height=480;input.sequence=1;input.time=10;
  for(int i=0;i<33;++i) {input.image[i][0]=.5f;input.image[i][1]=.5f;input.visibility[i]=input.presence[i]=.95f;}
  input.image[0][1]=.15f;
  input.image[7][1]=input.image[8][1]=.16f;
  input.image[11][0]=.6f;input.image[12][0]=.4f;
  input.image[11][1]=input.image[12][1]=.3f;
  input.image[13][0]=.7f;input.image[14][0]=.3f;
  input.image[15][0]=.8f;input.image[16][0]=.2f;
  input.image[15][1]=.1f;input.image[16][1]=.6f;
  for(int i=23;i<33;++i) {input.visibility[i]=input.presence[i]=0;input.image[i][1]=1.3f;}
  return input;
}
int main() {
  jd2015::DirectPose converter;
  auto input=fixture();auto pose=converter.Convert(input,10.05);
  require(pose.tracked,"visible upper body not tracked");
  require(pose.states[7]==2 && pose.states[11]==2,"visible wrists not tracked");
  require(pose.joints[7][1]>pose.joints[2][1],"raised left hand became torso");
  require(pose.joints[11][1]<pose.joints[2][1],"lowered right hand incorrectly raised");
  require(pose.joints[7][0]<pose.joints[11][0],"Kinect X axis points the wrong way");
  require(pose.states[14]==1 && pose.states[18]==1 && (pose.quality&8),"invisible legs reported measured");
  auto same=converter.Convert(input,10.1);
  require(same.joints==pose.joints,"duplicate frame smoothed twice");
  input.sequence=2;input.time=10.1;input.image[16][1]=.05f;
  auto moved=converter.Convert(input,10.12);
  require(moved.joints[11][1]>pose.joints[11][1],"right-hand image motion lost");
  require(moved.joints[7]==pose.joints[7],"right-hand movement moved left hand");
  require(!converter.Convert(input,10.5).tracked,"stale camera pose survived");
  input=fixture();input.seen=false;
  require(!converter.Convert(input,10.05).tracked,"no person became tracked");
  input=fixture();input.image[15][0]=std::numeric_limits<float>::quiet_NaN();
  pose=converter.Convert(input,10.05);
  require(pose.tracked && pose.states[7]!=2,"invalid wrist reported tracked");
  input=fixture();input.visibility[11]=0;
  require(!converter.Convert(input,10.05).tracked,"missing torso became tracked");
  {
    jd2015::DirectPose stable;
    auto quiet=fixture();quiet.time=20;
    auto initial=stable.Convert(quiet,20.01);
    for(int i=0;i<32;++i) {
      quiet.sequence++;quiet.time+=.04;
      initial=stable.Convert(quiet,quiet.time+.001);
    }
    float minimum=initial.joints[11][0],maximum=minimum;
    const double jitter_start=quiet.time;
    for(int i=1;i<=100;++i) {
      quiet.sequence++;quiet.time=jitter_start+i*.04;
      const float sign=i%2?1.0f:-1.0f;
      quiet.image[11][0]=.6f+sign*.008f;quiet.image[12][0]=.4f-sign*.008f;
      quiet.image[16][0]=.2f+sign*.0007f;
      auto filtered=stable.Convert(quiet,quiet.time+.001);
      require(filtered.tracked,"jitter caused tracking loss");
      minimum=std::min(minimum,filtered.joints[11][0]);maximum=std::max(maximum,filtered.joints[11][0]);
    }
    require(maximum-minimum<.002f,"shoulder jitter rescaled the stationary hand");
    quiet.sequence++;quiet.time+=.04;quiet.image[16][0]=.05f;
    (void)stable.Convert(quiet,quiet.time+.001);
    quiet.sequence++;quiet.time+=.04;
    auto fast=stable.Convert(quiet,quiet.time+.001);
    require(fast.joints[11][0]-initial.joints[11][0]>.15f,"fast intentional movement was suppressed");
    const auto observed=fast;
    quiet.sequence++;quiet.time+=.04;quiet.visibility[16]=.1f;quiet.image[16][1]=.9f;
    auto occluded=stable.Convert(quiet,quiet.time+.001);
    require(occluded.states[11]==1,"briefly hidden hand was marked measured");
    require(occluded.joints[11]==observed.joints[11],"hidden hand moved away from last observation");
    quiet.sequence++;quiet.time+=.3;
    auto lost=stable.Convert(quiet,quiet.time+.001);
    require(lost.states[11]==0,"long-missing hand remained inferred indefinitely");
    std::printf("Stationary hand jitter: %.3f mm; fast-motion response: %.1f mm in 80ms\n",(maximum-minimum)*1000,
      (fast.joints[11][0]-initial.joints[11][0])*1000);
  }
  std::puts("Direct pose tests passed: correct Kinect X, independent arms, stable scale, adaptive smoothing, occlusion, inferred legs, stale/invalid rejection.");
}
