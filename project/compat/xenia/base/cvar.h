#pragma once
#include "native_compat.h"
#define DEFINE_bool(name,value,...) namespace cvars { bool name=value; }
#define DEFINE_double(name,value,...) namespace cvars { double name=value; }
#define DEFINE_int32(name,value,...) namespace cvars { int32_t name=value; }
#define DEFINE_string(name,value,...) namespace cvars { std::string name=value; }
#define DEFINE_path(name,value,...) namespace cvars { std::filesystem::path name=value; }
#define DECLARE_bool(name) namespace cvars { extern bool name; }
#define DECLARE_double(name) namespace cvars { extern double name; }
#define DECLARE_int32(name) namespace cvars { extern int32_t name; }
#define DECLARE_string(name) namespace cvars { extern std::string name; }
#define DECLARE_path(name) namespace cvars { extern std::filesystem::path name; }
#define OVERRIDE_PERSIST_string(name,value) (::cvars::name=(value))
