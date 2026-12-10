#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <format>
#include <mutex>
#include <string>
#define XE_PLATFORM_LINUX 0
#define XE_PLATFORM_WIN32 1
namespace xe {
inline std::string path_to_utf8(const std::filesystem::path& p) {
  const auto value=p.u8string();
  return {reinterpret_cast<const char*>(value.data()),value.size()};
}
inline const std::string& strip_pii(const std::string& s) { return s; }
namespace utf8 {
inline std::string lower_ascii(std::string s) {
  for(char& c:s) if(c>='A' && c<='Z') c+=32;
  return s;
}
}
namespace filesystem {
inline FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
  std::wstring wide_mode; while(*mode) wide_mode+=wchar_t(*mode++);
  FILE* file=nullptr;
  _wfopen_s(&file,path.c_str(),wide_mode.c_str());
  return file;
}
}
template<typename... Args>
void NativeLog(std::format_string<Args...> format,Args&&... args) {
  static std::mutex log_mutex;
  const auto line=std::format(format,std::forward<Args>(args)...);
  std::lock_guard lock(log_mutex);
  std::fprintf(stderr,"%s\n",line.c_str());
}
}
#define XELOGI(...) ::xe::NativeLog(__VA_ARGS__)
#define XELOGW(...) ::xe::NativeLog(__VA_ARGS__)
#define XELOGE(...) ::xe::NativeLog(__VA_ARGS__)
#define XELOGD(...) ::xe::NativeLog(__VA_ARGS__)
