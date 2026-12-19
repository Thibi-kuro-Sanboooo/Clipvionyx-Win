#pragma once
#include <clipvionyx/core/store.hpp>
#include <stdexcept>
namespace clipvionyx {
// Input: owned top-down BGRA8 raster from raster(); output: 24bpp bottom-up BGR.
inline std::vector<std::uint8_t> bmp24(const Image& raster) {
  const auto w=raster.width,h=raster.height;
  if(!w||!h||uint64_t(w)*h>32000000||raster.format!=Encoding::dib||
     raster.bytes.size()!=40+uint64_t(w)*h*4)throw std::invalid_argument("BGRA dimensions");
  const size_t stride=(size_t(w)*3+3)&~size_t(3);
  std::vector<std::uint8_t> out(54+stride*h);
  auto put=[&](size_t off,uint32_t v,int bytes){for(int k=0;k<bytes;k++)out[off+k]=uint8_t(v>>(8*k));};
  out[0]='B';out[1]='M';put(2,uint32_t(out.size()),4);put(10,54,4);put(14,40,4);
  put(18,w,4);put(22,h,4);put(26,1,2);put(28,24,2);put(34,uint32_t(stride*h),4);
  for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++) {
    size_t p=40+(size_t(y)*w+x)*4,q=54+size_t(h-1-y)*stride+3*x;unsigned a=raster.bytes[p+3];
    for(unsigned k=0;k<3;k++)out[q+k]=uint8_t((unsigned(raster.bytes[p+k])*a+255*(255-a)+127)/255);
  }
  return out;
}
}
