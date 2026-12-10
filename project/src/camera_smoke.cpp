#include "native_camera.h"
#include "xenia/kernel/nui/kinect_camera.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
int main() {
  std::atomic<unsigned> depth=0,color=0;
  auto camera=OpenNativeCamera();
  if(!camera) return 1;
  if(!camera->Start([&](const uint8_t*,size_t n,uint32_t){if(n==camera->kDepthFrameBytes) ++depth;},
                    [&](const uint8_t*,size_t n,uint32_t){if(n==camera->kColorFrameBytes) ++color;})) return 2;
  std::this_thread::sleep_for(std::chrono::seconds(10));
  camera->Stop();
  std::printf("Native camera: depth=%u color=%u over 10 seconds\n",depth.load(),color.load());
  return depth>=30 && color>=30 ? 0 : 3;
}
