#pragma once
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
namespace jd2015 {
inline std::filesystem::path EnvPath(const char* name,const char* fallback) {
  const auto* value=std::getenv(name);
  return std::filesystem::u8path(value && *value ? value : fallback);
}
inline std::filesystem::path StateRoot() { return EnvPath("JD2015_STATE","../private/state"); }
inline float PlayerHeight() {
  const char* text=std::getenv("JD2015_HEIGHT");
  if(!text) return 1.45f;
  const float height=std::stof(text);
  if(!(height>=.8f && height<=2.5f)) throw std::runtime_error("JD2015_HEIGHT must be 0.8..2.5 metres");
  return height;
}
}
