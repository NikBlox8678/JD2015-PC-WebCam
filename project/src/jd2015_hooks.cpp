// jd2015 - ReXGlue Recompiled Project

#include "generated/default/jd2015_funcs.h"
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <map>
#include <mutex>
#include <rex/kernel/title_runtime.h>
#include <rex/filesystem/file_system.h>
#include <rex/xam/content_manager.h>

namespace {
std::mutex package_mutex;
std::map<std::string, std::string> opened_packages;
std::string Lower(std::string value) {
  for (char& c : value) c = char(std::tolower(static_cast<unsigned char>(c)));
  return value;
}

// JD2015 ships the exemplar and speech databases as STFS packages on disc.
// Mount their actual contents: the stock SDK currently rejects every open.
uint32_t OpenDiscPackage(uint32_t, MappedString root_ptr, MappedString path_ptr,
                         uint32_t, uint32_t, MappedU32 license, MappedVoid overlapped) {
  if (!root_ptr || !path_ptr) return 123;
  if (license) *license = 0;
  if (overlapped) return 50; // Async completion needs the runtime dispatcher.
  auto* runtime = rex::kernel::GetProcessRuntime();
  if (!runtime) return 2;
  auto& fs = runtime->GetFileSystem();
  auto root = Lower(std::string(root_ptr.GetValue()));
  auto path = std::string(path_ptr.GetValue());
  if (root.empty() || root.size()>42 || root.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return 123;
  std::lock_guard lock(package_mutex);
  if (fs.FindLink(root+":")) return 183;
  const auto separator = path.find(':');
  if (separator == std::string::npos) return 123;
  const auto drive = Lower(path.substr(0, separator))+":";
  auto target = fs.FindLink(drive);
  if (!target || !fs.Stat(path)) return 2;
  auto relative = path.substr(separator+1);
  std::replace(relative.begin(), relative.end(), '\\', '/');
  while (!relative.empty() && relative.front()=='/') relative.erase(0,1);
  const auto normalized = std::filesystem::path(relative).lexically_normal();
  if (normalized.is_absolute()) return 123;
  for (const auto& part : normalized) if (part == "..") return 123;
  for (const auto& mount : fs.GetMounts()) {
    if (Lower(mount.path) != Lower(*target) || mount.type != rex::filesystem::ProviderType::kHostDirectory) continue;
    rex::filesystem::MountEntry package;
    package.path = "\\Device\\JD2015Packages\\"+root;
    package.source = mount.source / normalized;
    package.type = rex::filesystem::ProviderType::kSTFS;
    package.flags = rex::filesystem::MountFlags::kSTFS;
    if (auto result = fs.Mount(package); !result) {
      std::fprintf(stderr, "JD2015 content mount failed: %s\n", result.error().message.c_str());
      return 1392;
    }
    if (auto linked = fs.Link(root+":", package.path); !linked) {
      (void)fs.Unmount(package.path);
      return 183;
    }
    opened_packages[root] = package.path;
    std::fprintf(stderr, "JD2015 mounted content %s from %s\n", root.c_str(), path.c_str());
    std::fflush(stderr);
    return 0;
  }
  return 50;
}

uint32_t CloseDiscPackage(MappedString root_ptr, MappedVoid overlapped) {
  if (!root_ptr) return 123;
  if (overlapped) return 50;
  auto* runtime = rex::kernel::GetProcessRuntime();
  if (!runtime) return 2;
  const auto root = Lower(std::string(root_ptr.GetValue()));
  std::lock_guard lock(package_mutex);
  const auto found = opened_packages.find(root);
  auto& manager = runtime->GetContentManager();
  if (found == opened_packages.end()) {
    const auto result = manager.CloseContent(root);
    return result ? 0 : (result.error().code ? uint32_t(result.error().code) : 2);
  }
  manager.CloseOpenedFilesFromContent(root);
  auto& fs = runtime->GetFileSystem();
  (void)fs.Unlink(root+":");
  (void)fs.Unmount(found->second);
  opened_packages.erase(found);
  return 0;
}
}

REX_EXPORT(__imp__XamContentOpenFile, OpenDiscPackage)
REX_EXPORT(__imp__XamContentClose, CloseDiscPackage)

// No Kinect Studio recording service is attached. A negative HRESULT lets the
// title use the sensor path instead of mistaking an untouched argument for success.
REX_HOOK_RAW(__imp__XamXStudioRequest) {
  ctx.r3.u64 = 0x80070057;
}
