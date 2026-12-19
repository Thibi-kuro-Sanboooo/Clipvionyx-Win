#include "../../src/windows/image_identity.hpp"
#include "../../src/windows/rect_svg.hpp"
#include "../../src/windows/bmp_output.hpp"
#include "../../src/windows/orientation.hpp"
#include <filesystem>
#include <iostream>
#include <fstream>
using namespace clipvionyx;
using namespace clipvionyx::image_id;
#define CHECK(v) do{if(!(v)){std::cerr<<__LINE__<<'\n';return 1;}}while(false)
int main(){
  constexpr std::string_view source=R13_FIXTURES;
  std::filesystem::path dir(std::u8string(source.begin(),source.end()));
  auto read=[&](const char* name){std::ifstream f(dir/name,std::ios::binary);if(!f)throw std::logic_error("missing fixture");return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});};
  struct Example{const char* name;const char* ext;unsigned frames;};
  for(auto e:{Example{"one.png","png",1},{"two.apng","apng",2},{"one.jfif","jpg",1},{"one.bmp","bmp",1},{"one.dib","dib",1},{"one.gif","gif",1},{"one.webp","webp",1},{"two.webp","webp",2},{"two.gif","gif",2},{"two.tiff","tif",2},{"multi.ico","ico",2},{"one.avif","avif",1}}){
    auto t=drop_policy::type(std::filesystem::path(e.name).wstring());auto d=identify(t,read(e.name));CHECK(std::string_view(d.ext)==e.ext&&d.frames==e.frames);
  }
  auto rejected=[&](T t,const auto& bytes){try{(void)identify(t,bytes);return false;}catch(const std::invalid_argument&){return true;}};
  CHECK(rejected(T::avif,read("two.avif")));CHECK(rejected(T::gif,read("one.png")));
  for(auto e:{"two.apng","two.webp"}){auto b=read(e);b.pop_back();CHECK(rejected(drop_policy::type(std::filesystem::path(e).wstring()),b));}
  auto s=read("rect.svg");auto d=rect_svg::Reader({(const char*)s.data(),s.size()}).read();CHECK(d.width==32&&d.height==24&&d.tiles[0].rgb==0x1482ff);
  bool refused=false;try{rect_svg::Reader("<svg width='1' height='1'><circle/></svg>").read();}catch(const std::invalid_argument&){refused=true;}CHECK(refused);
  Image orient{Encoding::dib,3,2,std::vector<uint8_t>(64)};
  for(unsigned i=0;i<6;i++)orient.bytes[40+4*i]=uint8_t('A'+i);
  const char* expected[]={"ABCDEF","CBAFED","FEDCBA","DEFABC","ADBECF","DAEBFC","FCEBDA","CFBEAD"};
  for(unsigned t=1;t<=8;++t){auto r=orient_display(orient,t);std::string pixels;for(int p=40;p<64;p+=4)pixels+=char(r.bytes[p]);
    CHECK(pixels==expected[t-1]);CHECK(r.width==(t>=5?2u:3u)&&r.height==(t>=5?3u:2u));}
  Image im{Encoding::dib,1,2,std::vector<uint8_t>(48)};im.bytes[40+2]=255;im.bytes[43]=255;auto o=bmp24(im);
  CHECK(o.size()==62&&o[0]=='B'&&o[1]=='M'&&o[54]==255&&o[55]==255&&o[56]==255&&o[58]==0&&o[59]==0&&o[60]==255);
}
