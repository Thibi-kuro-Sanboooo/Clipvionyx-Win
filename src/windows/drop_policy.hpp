#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <span>
namespace clipvionyx::drop_policy {
inline constexpr std::size_t max_items=32, max_path=1024, max_chars=16384;
inline constexpr std::uint64_t max_bytes=16ull<<20, total_bytes=48ull<<20, max_pixels=8000000;
constexpr wchar_t lower(wchar_t c) { return c>=L'A'&&c<=L'Z'?c+32:c; }
inline bool asciiEqual(std::wstring_view a,std::wstring_view b) {
  if(a.size()!=b.size())return false;
  for(std::size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;
  return true;
}
inline bool reserved(std::wstring_view part) {
  auto n=part.substr(0,part.find(L'.'));
  while(!n.empty()&&n.back()==L' ')n.remove_suffix(1);
  if(asciiEqual(n,L"con")||asciiEqual(n,L"prn")||asciiEqual(n,L"aux")||asciiEqual(n,L"nul")||
     asciiEqual(n,L"conin$")||asciiEqual(n,L"conout$"))return true;
  if(n.size()!=4||(!asciiEqual(n.substr(0,3),L"com")&&!asciiEqual(n.substr(0,3),L"lpt")))return false;
  return (n[3]>=L'0'&&n[3]<=L'9')||n[3]==L'¹'||n[3]==L'²'||n[3]==L'³';
}
inline bool path(std::wstring_view s) {
  if(s.size()<4||s.size()>max_path||lower(s[0])<L'a'||lower(s[0])>L'z'||s[1]!=L':'||s[2]!=L'\\')return false;
  for(std::size_t at=3;;) {
    auto end=s.find(L'\\',at),partEnd=end==s.npos?s.size():end;
    auto v=s.substr(at,partEnd-at);
    if(v.empty()||v.size()>255||v.back()==L'.'||v.back()==L' '||reserved(v))return false;
    for(auto c:v)if(c<32||c==L'/'||c==L':'||c==L'*'||c==L'?'||c==L'"'||c==L'<'||c==L'>'||c==L'|')return false;
    if(end==s.npos) return true;
    at=end+1;
  }
}
// DROPFILES Unicode multistring: padding may follow the terminator, but
// missing terminators, embedded empty lists and excessive input fail closed.
inline std::vector<std::wstring> unpack(std::span<const wchar_t> input) {
 std::vector<std::wstring> out;std::size_t i=0,units=0;
 while(i<input.size()&&input[i]){
  auto start=i;while(i<input.size()&&input[i])++i;
  auto n=i-start;units+=n;
  if(n>max_path||units>max_chars||out.size()>=max_items||i==input.size())return {};
  out.emplace_back(input.data()+start,n);++i;
 }
 return i<input.size()?out:std::vector<std::wstring>{};
}
inline bool sameFile(std::uint32_t vol1,std::uint32_t hi1,std::uint32_t lo1,
                     std::uint32_t vol2,std::uint32_t hi2,std::uint32_t lo2) {
 return (hi1||lo1)&&vol1==vol2&&hi1==hi2&&lo1==lo2;
}
enum class Type { metadata, png, jpeg, bmp, dib, gif, tiff, ico, webp, avif, heif, svg, unsupportedImage };
inline Type type(std::wstring_view name) {
  auto dot=name.rfind(L'.');
  if(dot==name.npos)return Type::metadata;
  auto ext=name.substr(dot);
  if(asciiEqual(ext,L".png")||asciiEqual(ext,L".apng"))return Type::png;
  if(asciiEqual(ext,L".jpg")||asciiEqual(ext,L".jpeg")||asciiEqual(ext,L".jpe")||asciiEqual(ext,L".jfif"))return Type::jpeg;
  if(asciiEqual(ext,L".bmp"))return Type::bmp;
  if(asciiEqual(ext,L".dib"))return Type::dib;if(asciiEqual(ext,L".gif"))return Type::gif;
  if(asciiEqual(ext,L".tif")||asciiEqual(ext,L".tiff"))return Type::tiff;if(asciiEqual(ext,L".ico"))return Type::ico;
  if(asciiEqual(ext,L".webp"))return Type::webp;if(asciiEqual(ext,L".avif"))return Type::avif;
  if(asciiEqual(ext,L".heic")||asciiEqual(ext,L".heif"))return Type::heif;
  if(asciiEqual(ext,L".svg"))return Type::svg;
  for(auto e:{L".jxr",L".tif",L".tiff",L".dib",L".webp",L".avif",L".heic",L".heif",L".svg",L".svgz",L".ico",L".cur",L".jfif",L".jxl",L".apng",L".jp2",L".psd",L".raw",L".dng",L".tga",L".emf",L".wmf"})if(asciiEqual(ext,e))return Type::unsupportedImage;
  return Type::metadata;
}
inline bool fits(std::uint64_t size,std::uint64_t used) {return used<=total_bytes&&size<=total_bytes-used;}
inline bool dimensions(std::uint32_t w,std::uint32_t h) {return w&&h&&std::uint64_t(w)*h<=max_pixels;}
}
