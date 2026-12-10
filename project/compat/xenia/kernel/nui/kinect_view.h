#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include <chrono>
#include <cstring>
#include "direct_pose.h"
// Host capture can run independently of an overlay. This retains the latest
// real camera image/pose for diagnostics; no synthetic tracking is published.
namespace xe::kernel::nui {
class KinectView {
 public:
  static constexpr int kLandmarks=33;
  enum class Preview { kOff,kShowing,kNoCamera };
  struct Webcam {
    std::string name;
    float frames_per_second=0,pose_ms=0,distance=0,play_distance=0,tilt_degrees=0;
    bool seen=false,settled=false,legs_seen=false;
    float landmarks[33][2]{},visibility[33]{},world[33][3]{},presence[33]{};
  };
  struct Snapshot {
    std::vector<uint8_t> pixels;
    int width=0,height=0;
    Webcam webcam;
    unsigned players=0,left=0,right=0;
  };
  Snapshot Read() {
    std::lock_guard lock(mutex_);
    return {pixels_,width_,height_,status_,players_,left_,right_};
  }
  jd2015::PoseInput ReadPose() {
    std::lock_guard lock(mutex_);
    jd2015::PoseInput pose;
    pose.seen=status_.seen;pose.width=width_;pose.height=height_;
    pose.sequence=sequence_;pose.time=sample_time_;
    std::memcpy(pose.image,status_.landmarks,sizeof(pose.image));
    std::memcpy(pose.world,status_.world,sizeof(pose.world));
    std::memcpy(pose.visibility,status_.visibility,sizeof(pose.visibility));
    std::memcpy(pose.presence,status_.presence,sizeof(pose.presence));
    return pose;
  }
  void PublishTracking(unsigned players,unsigned left,unsigned right) {
    std::lock_guard lock(mutex_);players_=players;left_=left;right_=right;
  }
  static KinectView& Get() { static KinectView view; return view; }
  bool shown() const { return true; }
  void Clear() { std::lock_guard lock(mutex_); pixels_.clear(); status_={}; sequence_=0; players_=left_=right_=0; }
  void SetPreview(Preview p) { preview_=p; }
  void PublishPackedDepth(const uint8_t*) {}
  void PublishColor(const uint8_t*) {}
  void PublishWebcam(const uint8_t* pixels,int width,int height,const Webcam& status) {
    std::lock_guard lock(mutex_);
    pixels_.assign(pixels,pixels+size_t(width)*height*3); status_=status;
    width_=width;height_=height;
    ++sequence_;sample_time_=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }
 private:
  std::mutex mutex_;
  std::vector<uint8_t> pixels_;
  Webcam status_;
  int width_=0,height_=0;
  unsigned players_=0,left_=0,right_=0;
  uint64_t sequence_=0;
  double sample_time_=0;
  Preview preview_=Preview::kOff;
};
}
