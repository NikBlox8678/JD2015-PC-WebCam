// Stateful LZX/LDI adapter. Stream handling follows Xenia's LzxFrameDecoder
// (Copyright 2013 Ben Vanik, BSD-3-Clause). libmspack is LGPL-2.1.
#include <rex/ppc/hook.h>
#include <algorithm>
#include <bit>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
extern "C" {
#include <mspack.h>
#include <lzx.h>
void xenia_log(const char* format, ...) {
  va_list args;
  va_start(args, format);
  std::vfprintf(stderr, format, args);
  va_end(args);
}
}

namespace {
struct Buffer { uint8_t* data = nullptr; size_t length = 0, offset = 0; };
int Read(mspack_file* file, void* dest, int bytes) {
  auto& b = *reinterpret_cast<Buffer*>(file);
  if (bytes < 0 || b.offset > b.length) return -1;
  const auto n = std::min(size_t(bytes), b.length-b.offset);
  if (n) std::memcpy(dest, b.data+b.offset, n);
  b.offset += n;
  return int(n);
}
int Write(mspack_file* file, void* source, int bytes) {
  auto& b = *reinterpret_cast<Buffer*>(file);
  if (bytes < 0 || b.offset > b.length) return -1;
  const auto n = std::min(size_t(bytes), b.length-b.offset);
  if (n) std::memcpy(b.data+b.offset, source, n);
  b.offset += n;
  return int(n);
}
void* Alloc(mspack_system*, size_t bytes) { return std::calloc(1, bytes); }
void Free(void* p) { std::free(p); }
void Copy(void* from, void* to, size_t bytes) { std::memcpy(to, from, bytes); }
class Decoder {
 public:
  explicit Decoder(uint32_t window) : bits_(std::countr_zero(window)) {
    system_.read = Read; system_.write = Write;
    system_.alloc = Alloc; system_.free = Free; system_.copy = Copy;
  }
  ~Decoder() { lzxd_free(stream_); }
  bool Reset() {
    lzxd_free(stream_);
    stream_ = lzxd_init(&system_, reinterpret_cast<mspack_file*>(&input_),
        reinterpret_cast<mspack_file*>(&output_), bits_, 0, 0x8000, 0, 0);
    return stream_ != nullptr;
  }
  bool Decode(uint8_t* source, uint32_t size, uint8_t* dest, uint32_t length) {
    if (!stream_) return false;
    input_ = {source,size,0}; output_ = {dest,length,0};
    stream_->i_ptr = stream_->i_end = stream_->inbuf;
    stream_->bit_buffer = 0; stream_->bits_left = 0; stream_->input_end = 0;
    lzxd_set_output_length(stream_, stream_->offset+length);
    return lzxd_decompress(stream_, length-1)==MSPACK_ERR_OK &&
           lzxd_decompress(stream_, 1)==MSPACK_ERR_OK && output_.offset==length;
  }
 private:
  unsigned bits_;
  mspack_system system_{};
  Buffer input_, output_;
  lzxd_stream* stream_ = nullptr;
};
std::mutex contexts_mutex;
std::map<uint32_t, std::unique_ptr<Decoder>> contexts;
uint32_t next_handle = 0x1D100000;

uint32_t Create(MappedU32, MappedU32 config, uint32_t, uint32_t, uint32_t,
                MappedU32 source_min, MappedU32 handle) {
  if (!config || !handle) return 2;
  *handle = 0;
  const uint32_t window = *config;
  if (!std::has_single_bit(window) || window<0x8000 || window>0x200000) return 5;
  auto decoder = std::make_unique<Decoder>(window);
  if (!decoder->Reset()) return 1;
  std::lock_guard lock(contexts_mutex);
  const uint32_t id = next_handle++;
  contexts.emplace(id, std::move(decoder));
  *handle = id;
  if (source_min) *source_min = 0x9800;
  std::fprintf(stderr, "JD2015 LDI context %08X window=%u\n", id, window);
  return 0;
}
uint32_t Decompress(uint32_t handle, MappedVoid source, uint32_t size,
                    MappedVoid dest, MappedU32 dest_size) {
  if (!source || !dest || !dest_size) return 2;
  const uint32_t length = *dest_size;
  if (!length || length>0x8000) return 3;
  if (size>0x9800) return 2;
  std::lock_guard lock(contexts_mutex);
  const auto entry = contexts.find(handle);
  if (entry==contexts.end()) return 2;
  return entry->second->Decode(source.As<uint8_t*>(),size,dest.As<uint8_t*>(),length) ? 0 : 4;
}
uint32_t Reset(uint32_t handle) {
  std::lock_guard lock(contexts_mutex);
  const auto entry = contexts.find(handle);
  return entry==contexts.end() ? 2 : entry->second->Reset() ? 0 : 1;
}
uint32_t Destroy(uint32_t handle) {
  std::lock_guard lock(contexts_mutex);
  return contexts.erase(handle) ? 0 : 2;
}
}
REX_EXPORT(__imp__LDICreateDecompression, Create)
REX_EXPORT(__imp__LDIDecompress, Decompress)
REX_EXPORT(__imp__LDIResetDecompression, Reset)
REX_EXPORT(__imp__LDIDestroyDecompression, Destroy)
