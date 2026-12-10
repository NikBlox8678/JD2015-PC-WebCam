#include "native_camera.h"
#include "runtime_paths.h"
#include "xenia/base/cvar.h"
#include "xenia/kernel/nui/kinect_camera.h"
#include <cstdlib>
DECLARE_string(kinect_camera);
DECLARE_string(kinect_webcam);
DECLARE_double(kinect_webcam_player_height);
DECLARE_double(kinect_webcam_depth_gain);
DECLARE_path(kinect_webcam_models_path);
DECLARE_path(kinect_webcam_test_recording);
namespace cvars { bool log_kinect=true; }
std::unique_ptr<xe::kernel::nui::KinectCamera> OpenNativeCamera() {
  cvars::kinect_camera="webcam";
  cvars::kinect_webcam=std::getenv("JD2015_CAMERA") ? std::getenv("JD2015_CAMERA") : "";
  cvars::kinect_webcam_player_height=jd2015::PlayerHeight();
  cvars::kinect_webcam_depth_gain=1.0;
  cvars::kinect_webcam_models_path=jd2015::EnvPath("JD2015_MODELS","../private/kinect");
  if(const auto* replay=std::getenv("JD2015_WEBCAM_REPLAY")) {
    cvars::kinect_webcam_test_recording=std::filesystem::path(replay);
    std::fprintf(stderr,"JD2015 TEST REPLAY: recorded video replaces the live webcam for this process\n");
  } else cvars::kinect_webcam_test_recording.clear();
  return xe::kernel::nui::KinectCamera::Open(cvars::kinect_webcam_models_path.parent_path());
}
