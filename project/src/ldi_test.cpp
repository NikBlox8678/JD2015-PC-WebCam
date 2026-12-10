#include <rex/ppc/hook.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>
REX_EXTERN(__imp__LDICreateDecompression);
REX_EXTERN(__imp__LDIDecompress);
REX_EXTERN(__imp__LDIResetDecompression);
REX_EXTERN(__imp__LDIDestroyDecompression);
namespace {
std::vector<uint8_t> Block(const std::vector<uint8_t>& bytes,bool first) {
  // A standard LZX uncompressed block, packed into little-endian 16-bit words.
  std::vector<unsigned> bits;
  auto emit=[&](uint32_t value,unsigned count){while(count) bits.push_back((value>>--count)&1);};
  if(first) emit(0,1); // No Intel E8 transform header.
  emit(3,3);emit(uint32_t(bytes.size()),24);
  while(bits.size()%16) bits.push_back(0);
  std::vector<uint8_t> result;
  for(size_t i=0;i<bits.size();i+=16) {
    uint16_t word=0;for(unsigned j=0;j<16;++j) word=uint16_t((word<<1)|bits[i+j]);
    result.push_back(uint8_t(word));result.push_back(uint8_t(word>>8));
  }
  for(int i=0;i<3;++i) {result.push_back(1);result.insert(result.end(),3,0);}
  result.insert(result.end(),bytes.begin(),bytes.end());
  if(bytes.size()%2) result.push_back(0);
  return result;
}
}
int main() {
  std::vector<uint8_t> memory(0x30000,0);
  auto* base=memory.data();PPCContext ctx{};
  auto put=[&](uint32_t p,uint32_t v){*reinterpret_cast<be_u32*>(base+p)=v;};
  auto read=[&](uint32_t p){return uint32_t(*reinterpret_cast<be_u32*>(base+p));};
  auto expect=[&](bool value,const char* name){if(!value){std::fprintf(stderr,"LDI test failed: %s\n",name);std::exit(1);}};
  put(0x1000,0x8000);
  ctx.r3.u64=0;ctx.r4.u64=0x1000;ctx.r5.u64=0;ctx.r6.u64=0;ctx.r7.u64=0;ctx.r8.u64=0x1008;ctx.r9.u64=0x1004;
  __imp__LDICreateDecompression(ctx,base);
  expect(ctx.r3.u32==0 && read(0x1008)==0x9800,"create");
  const auto handle=read(0x1004);
  auto decode=[&](const std::vector<uint8_t>& payload,bool first) {
    const auto compressed=Block(payload,first);
    std::memcpy(base+0x2000,compressed.data(),compressed.size());
    std::memset(base+0x12000,0xCC,payload.size());
    put(0x100C,uint32_t(payload.size()));
    ctx.r3.u64=handle;ctx.r4.u64=0x2000;ctx.r5.u64=compressed.size();ctx.r6.u64=0x12000;ctx.r7.u64=0x100C;
    __imp__LDIDecompress(ctx,base);
    expect(ctx.r3.u32==0,"decompress status");
    expect(std::memcmp(base+0x12000,payload.data(),payload.size())==0,"decompressed bytes");
  };
  std::vector<uint8_t> large(32768),tail(63);
  for(size_t i=0;i<large.size();++i) large[i]=uint8_t(i*37+5);
  for(size_t i=0;i<tail.size();++i) tail[i]=uint8_t(i*11+9);
  decode(large,true);decode(tail,false);
  ctx.r3.u64=handle;__imp__LDIResetDecompression(ctx,base);expect(ctx.r3.u32==0,"reset");
  decode(tail,true);
  ctx.r3.u64=handle;__imp__LDIDestroyDecompression(ctx,base);expect(ctx.r3.u32==0,"destroy");
  ctx.r3.u64=handle;__imp__LDIResetDecompression(ctx,base);expect(ctx.r3.u32==2,"reject destroyed handle");
  std::puts("LDI tests passed: full frame, continuing short frame, reset, exact bytes, destroyed handle.");
}
