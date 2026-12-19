#pragma once
#include <clipvionyx/core/store.hpp>
#include <cstring>
#include <stdexcept>
namespace clipvionyx {
// Apply EXIF/TIFF orientation to an owned, top-down 40-byte BGRA DIB.
// Encoded originals and metadata are never changed.
inline Image orient_display(Image im,unsigned tag){
 if(tag<2||tag>8)return im;
 const unsigned w=im.width,h=im.height;
 if(!w||!h||uint64_t(w)*h>8000000||im.format!=Encoding::dib||
    im.bytes.size()!=40+4ull*w*h)throw std::invalid_argument("orientation geometry");
 const auto ow=tag>=5?h:w,oh=tag>=5?w:h;
 Image out{Encoding::dib,ow,oh,std::vector<uint8_t>(im.bytes.size())};
 memcpy(out.bytes.data(),im.bytes.data(),40);const auto ohi=-int32_t(oh);
 memcpy(out.bytes.data()+4,&ow,4);memcpy(out.bytes.data()+8,&ohi,4);
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
   unsigned dx=x,dy=y;switch(tag){
    case 2:dx=w-1-x;break;case 3:dx=w-1-x;dy=h-1-y;break;case 4:dy=h-1-y;break;
    case 5:dx=y;dy=x;break;case 6:dx=h-1-y;dy=x;break;
    case 7:dx=h-1-y;dy=w-1-x;break;case 8:dx=y;dy=w-1-x;break;
   }memcpy(out.bytes.data()+40+4*(size_t(dy)*ow+dx),im.bytes.data()+40+4*(size_t(y)*w+x),4);
 }return out;
}
}
