#pragma once
#include <bit>
#include <cstdint>
#include <cstring>
namespace xe {
template<typename T> T load_and_swap(const void* pointer) {
  T value; std::memcpy(&value,pointer,sizeof(value)); return std::byteswap(value);
}
template<typename T> void store_and_swap(void* pointer,T value) {
  value=std::byteswap(value); std::memcpy(pointer,&value,sizeof(value));
}
}
