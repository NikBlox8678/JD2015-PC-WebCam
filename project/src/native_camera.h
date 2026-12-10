#pragma once
#include <filesystem>
#include <memory>
namespace xe::kernel::nui { class KinectCamera; }
std::unique_ptr<xe::kernel::nui::KinectCamera> OpenNativeCamera();
