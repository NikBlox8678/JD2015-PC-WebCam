#include <chrono>
#include <thread>

#include "third_party/catch/include/catch.hpp"
#include "xenia/base/cvar.h"
#include "xenia/kernel/nui/kinect_view.h"

DECLARE_bool(kinect_webcam_preview_mirror);

TEST_CASE("Webcam preview mirroring leaves input pose untouched",
          "[kinect-preview]") {
  using xe::kernel::nui::KinectView;
  auto& view = KinectView::Get();
  struct Restore {
    KinectView& view;
    bool mirror = cvars::kinect_webcam_preview_mirror;
    ~Restore() {
      view.RemoveViewer();
      cvars::kinect_webcam_preview_mirror = mirror;
    }
  } restore{view};
  view.AddViewer();
  const uint8_t pixels[] = {10, 20, 30, 40, 50, 60};
  KinectView::Webcam pose;
  pose.seen = true;
  pose.landmarks[0][0] = 0.25f;
  pose.landmarks[0][1] = 0.4f;
  for (bool mirror : {false, true}) {
    cvars::kinect_webcam_preview_mirror = mirror;
    std::this_thread::sleep_for(std::chrono::milliseconds(70));
    view.PublishWebcam(pixels, 2, 1, pose);
    const auto snapshot = view.Take();
    REQUIRE(snapshot.webcam.rgba.front() == (mirror ? 40 : 10));
    REQUIRE(snapshot.webcam_status.landmarks[0][0] ==
            Approx(mirror ? 0.75f : 0.25f));
    REQUIRE(snapshot.webcam_status.landmarks[0][1] == Approx(0.4f));
    REQUIRE(pose.landmarks[0][0] == Approx(0.25f));
    REQUIRE(pixels[0] == 10);
  }
}
