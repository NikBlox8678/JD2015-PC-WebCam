#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <thread>

#include "third_party/catch/include/catch.hpp"
#include "xenia/base/cvar.h"
#include "xenia/kernel/nui/kinect_camera.h"
#include "xenia/kernel/nui/kinect_view.h"

DECLARE_string(kinect_camera);
DECLARE_string(kinect_webcam);
DECLARE_path(kinect_webcam_models_path);
DECLARE_path(kinect_onnxruntime_path);

// Opt-in only: opens the selected physical camera, keeps frames in memory,
// and checks the same backend that supplies camera frames to guest titles.
TEST_CASE("Webcam supplies Kinect frames on real hardware",
          "[.][webcam-hardware]") {
  const char* root_value = std::getenv("XENIA_WEBCAM_SMOKE_ROOT");
  REQUIRE(root_value != nullptr);
  const std::filesystem::path root(root_value);
  cvars::kinect_camera = "webcam";
  const char* camera_name = std::getenv("XENIA_WEBCAM_SMOKE_CAMERA");
  cvars::kinect_webcam = camera_name ? camera_name : "";
  cvars::kinect_webcam_models_path = root / "kinect";
  cvars::kinect_onnxruntime_path = root / "kinect" / "onnxruntime.dll";

  using xe::kernel::nui::KinectCamera;
  auto& view = xe::kernel::nui::KinectView::Get();
  struct Viewer {
    xe::kernel::nui::KinectView& view;
    explicit Viewer(xe::kernel::nui::KinectView& value) : view(value) {
      view.AddViewer();
    }
    ~Viewer() { view.RemoveViewer(); }
  } viewer(view);
  auto camera = KinectCamera::Open(root);
  REQUIRE(camera != nullptr);
  REQUIRE(camera->NeedsSimulatedMotor());
  REQUIRE(camera->IsColorRegistered());
  std::atomic<unsigned> depth_frames{0}, color_frames{0}, invalid_frames{0};
  struct StopCamera {
    KinectCamera& camera;
    ~StopCamera() { camera.Stop(); }
  } stop_camera{*camera};
  const bool started = camera->Start(
      [&](const uint8_t* data, size_t size, uint32_t) {
        if (data && size == KinectCamera::kDepthFrameBytes) {
          ++depth_frames;
        } else {
          ++invalid_frames;
        }
      },
      [&](const uint8_t* data, size_t size, uint32_t) {
        if (data && size == KinectCamera::kColorFrameBytes) {
          ++color_frames;
        } else {
          ++invalid_frames;
        }
      });
  REQUIRE(started);
  bool saw_pose = false, saw_legs = false;
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (std::chrono::steady_clock::now() < end) {
    const auto snapshot = view.Take();
    saw_pose |= snapshot.webcam_status.seen;
    saw_legs |= snapshot.webcam_status.legs_seen;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  camera->Stop();
  const auto snapshot = view.Take();
  const auto& status = snapshot.webcam_status;
  const auto& picture = snapshot.webcam;
  REQUIRE(picture.width > 1);
  REQUIRE(picture.height > 1);
  REQUIRE(picture.rgba.size() == size_t(picture.width) * picture.height * 4);
  double sum = 0, sum_squared = 0, neighbor_delta = 0;
  size_t neighbors = 0;
  auto brightness = [&](int x, int y) {
    const auto* p = &picture.rgba[(size_t(y) * picture.width + x) * 4];
    return (double(p[0]) + p[1] + p[2]) / 3.0;
  };
  for (int y = 0; y < picture.height; ++y) {
    for (int x = 0; x < picture.width; ++x) {
      const double value = brightness(x, y);
      sum += value;
      sum_squared += value * value;
      if (x) {
        neighbor_delta += std::abs(value - brightness(x - 1, y));
        ++neighbors;
      }
      if (y) {
        neighbor_delta += std::abs(value - brightness(x, y - 1));
        ++neighbors;
      }
    }
  }
  const double pixels = double(picture.width) * picture.height;
  const double contrast = std::sqrt(std::max(0.0, sum_squared / pixels -
                                                    (sum / pixels) * (sum / pixels)));
  neighbor_delta /= double(neighbors);
  std::cout << "Webcam: " << status.name << "; depth frames="
            << depth_frames.load() << "; color frames=" << color_frames.load()
            << "; pose seen=" << saw_pose << "; legs seen=" << saw_legs
            << "; pose fps=" << status.frames_per_second
            << "; image contrast=" << contrast
            << "; neighbor delta=" << neighbor_delta << '\n';
  // An ordinary camera scene has spatially related pixels. Random buffer
  // data can have valid dimensions and timestamps but fails this check.
  REQUIRE(neighbor_delta < contrast * 0.8 + 2.0);
  REQUIRE(invalid_frames.load() == 0);
  REQUIRE(depth_frames.load() > 0);
  REQUIRE(color_frames.load() > 0);
}
