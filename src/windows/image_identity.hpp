#pragma once
#include "drop_policy.hpp"
#include <array>
#include <cstring>
#include <stdexcept>
namespace clipvionyx::image_id {
using B=std::span<const uint8_t>;using T=drop_policy::Type;
struct Info{const char* ext;unsigned frames=1;};
inline void need(bool yes){if(!yes)throw std::invalid_argument("image container");}
inline bool eq(B b,size_t p,std::string_view s){return p<=b.size()&&s.size()<=b.size()-p&&!memcmp(b.data()+p,s.data(),s.size());}
inline unsigned get(B b,size_t p,unsigned n,bool be=false){need(p<=b.size()&&n&&n<=4&&n<=b.size()-p);unsigned v=0;for(unsigned i=0;i<n;++i)v=v*256+b[p+(be?i:n-1-i)];return v;}
inline void bound(unsigned w,unsigned h,unsigned n){need(n&&n<=256&&drop_policy::dimensions(w,h)&&uint64_t(w)*h*n<=32000000);}
inline unsigned crc(B b){static constexpr auto tab=[] {std::array<unsigned,256> t{};for(unsigned i=0;i<256;++i){auto c=i;for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0u);t[i]=c;}return t;}();unsigned n=~0u;for(auto x:b)n=tab[(n^x)&255]^(n>>8);return ~n;}
inline Info identify(T t,B b){
 need(b.size()>=4&&b.size()<=drop_policy::max_bytes);
 switch(t){
 case T::png:{need(eq(b,0,std::string_view("\x89PNG\r\n\x1a\n",8)));unsigned w=0,h=0,n=1,seen=0,seq=0;bool anim=false,idat=false;
 for(size_t p=8;p<b.size();){need(b.size()-p>=12);auto len=get(b,p,4,true);need(len<=b.size()-p-12&&crc(b.subspan(p+4,len+4))==get(b,p+8+len,4,true));
 if(p==8){need(eq(b,p+4,"IHDR")&&len==13);w=get(b,p+8,4,true);h=get(b,p+12,4,true);bound(w,h,1);}
 if(eq(b,p+4,"acTL")){need(!anim&&!idat&&len==8);anim=true;n=get(b,p+8,4,true);bound(w,h,n);}
 if(eq(b,p+4,"fcTL")){need(anim&&len==26&&get(b,p+8,4,true)==seq++&&++seen<=n);auto fw=get(b,p+12,4,true),fh=get(b,p+16,4,true);need(fw&&fh&&uint64_t(fw)+get(b,p+20,4,true)<=w&&uint64_t(fh)+get(b,p+24,4,true)<=h);}
 if(eq(b,p+4,"fdAT"))need(anim&&idat&&seen&&len>4&&get(b,p+8,4,true)==seq++);
 if(eq(b,p+4,"IDAT"))idat=true;
 if(eq(b,p+4,"IEND")){need(!len&&p+12==b.size()&&idat&&(!anim||seen==n));return {anim?"apng":"png",n};}
 p+=12+len;}break;}
 case T::jpeg:need(get(b,0,3,true)==0xffd8ff);return {"jpg"};
 case T::bmp:need(eq(b,0,"BM"));return {"bmp"};
 case T::dib:need(get(b,0,4)==40||get(b,0,4)==108||get(b,0,4)==124);return {"dib"};
 case T::gif:need(eq(b,0,"GIF89a")||eq(b,0,"GIF87a"));bound(get(b,6,2),get(b,8,2),1);return {"gif"};
 case T::tiff:need(get(b,0,4,true)==0x49492a00u||get(b,0,4,true)==0x4d4d002au);return {"tif"};
 case T::ico:need(get(b,0,4,true)==0x100);need(get(b,4,2)&&get(b,4,2)<=256);return {"ico",get(b,4,2)};
 case T::webp:{need(eq(b,0,"RIFF")&&eq(b,8,"WEBP")&&get(b,4,4)==b.size()-8);unsigned w=0,h=0,n=0;bool anim=false,head=false,still=false;
 for(size_t p=12;p<b.size();){need(b.size()-p>=8);auto len=get(b,p+4,4);need(len<=b.size()-p-8&&len+(len&1u)<=b.size()-p-8);
 if(eq(b,p,"VP8X")){need(p==12&&len==10);w=1+get(b,p+12,3);h=1+get(b,p+15,3);bound(w,h,1);anim=b[p+8]&2;}
 else if(eq(b,p,"ANIM")){need(anim&&!head&&len==6);head=true;}
 else if(eq(b,p,"ANMF")){need(anim&&head&&len>=24);bound(w,h,++n);auto fw=1+get(b,p+14,3),fh=1+get(b,p+17,3);need(uint64_t(2)*get(b,p+8,3)+fw<=w&&uint64_t(2)*get(b,p+11,3)+fh<=h);
 bool image=false;for(size_t q=p+24,end=p+8+len;q<end;){need(end-q>=8);auto k=get(b,q+4,4);need(k&&k<=end-q-8&&k+(k&1u)<=end-q-8);if(eq(b,q,"VP8 ")||eq(b,q,"VP8L")){need(!image);image=true;}else need(eq(b,q,"ALPH")&&!image);q+=8+k+(k&1u);}need(image);}
 else if(eq(b,p,"VP8 ")||eq(b,p,"VP8L")){need(!anim&&len);still=true;}p+=8+len+(len&1u);}
 need(anim?n>0:still);return {"webp",n?n:1};}
 case T::avif:case T::heif:{need(eq(b,4,"ftyp"));auto len=get(b,0,4,true);need(len>=16&&len<=b.size()&&len%4==0);bool av=false,he=false;
 for(size_t i=8;i<len;i+=4){if(i==12)continue;av|=eq(b,i,"avif");he|=eq(b,i,"heic")||eq(b,i,"heix")||eq(b,i,"mif1");need(!eq(b,i,"avis")&&!eq(b,i,"msf1")&&!eq(b,i,"hevc")&&!eq(b,i,"hevx"));}
 need(t==T::avif?av:he&&!av);return {av?"avif":"heic"};}
 default:break;}throw std::invalid_argument("image container");
}
}
