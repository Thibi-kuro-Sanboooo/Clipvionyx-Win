#pragma once
#include "drop_policy.hpp"
#include <array>
#include <charconv>
#include <stdexcept>
#include <vector>
namespace clipvionyx::rect_svg {
// Deliberately not XML: literal namespace, positive integer viewport and solid rects only.
// Reject an unknown token anywhere rather than rendering a partial document.
struct Tile {unsigned x,y,w,h;uint32_t rgb;};
struct Drawing {unsigned width{},height{};std::vector<Tile> tiles;};
class Reader {
  std::string_view s;
  void require(bool v){if(!v)throw std::invalid_argument("outside closed SVG rectangle subset");}
  bool ws(char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
  void space(){while(!s.empty()&&ws(s.front()))s.remove_prefix(1);}
  void take(std::string_view k){require(s.starts_with(k));s.remove_prefix(k.size());}
  unsigned dec(std::string_view v){unsigned n{};auto r=std::from_chars(v.data(),v.data()+v.size(),n);require(!v.empty()&&r.ec==std::errc{}&&r.ptr==v.data()+v.size());return n;}
  uint32_t rgb(std::string_view v){require(v.size()==7&&v[0]=='#');unsigned n{};auto r=std::from_chars(v.data()+1,v.data()+7,n,16);require(r.ec==std::errc{}&&r.ptr==v.data()+7);return n;}
  template<size_t N> auto attrs(const std::array<std::string_view,N>& names,std::string_view end){
    std::array<std::string_view,N> out{};while(true){
      if(s.starts_with(end)){take(end);break;}require(!s.empty()&&ws(s.front()));space();if(s.starts_with(end))continue;
      size_t p=0;while(p<s.size()&&s[p]>='a'&&s[p]<='z')++p;auto k=s.substr(0,p);size_t ix=0;while(ix<N&&names[ix]!=k)++ix;
      require(ix<N&&out[ix].empty());s.remove_prefix(p);space();take("=");space();require(!s.empty()&&(s.front()=='"'||s.front()=='\''));auto q=s.front();s.remove_prefix(1);
      auto last=s.find(q);require(last!=s.npos&&last>0&&last<=64);out[ix]=s.substr(0,last);s.remove_prefix(last+1);
    }return out;
  }
 public: explicit Reader(std::string_view text):s(text){}
  Drawing read(){using namespace std::string_view_literals;require(s.size()<=65536);space();take("<svg");auto a=attrs(std::array{"xmlns"sv,"width"sv,"height"sv},">");
    require(a[0]=="http://www.w3.org/2000/svg");Drawing d{dec(a[1]),dec(a[2]),{}};require(drop_policy::dimensions(d.width,d.height));
    space();while(!s.starts_with("</svg>")){take("<rect");auto b=attrs(std::array{"x"sv,"y"sv,"width"sv,"height"sv,"fill"sv},"/>");
      Tile t{b[0].empty()?0:dec(b[0]),b[1].empty()?0:dec(b[1]),dec(b[2]),dec(b[3]),rgb(b[4])};
      require(d.tiles.size()<256&&t.w&&t.h&&uint64_t(t.x)+t.w<=d.width&&uint64_t(t.y)+t.h<=d.height);d.tiles.push_back(t);space();}
    take("</svg>");space();require(s.empty()&&!d.tiles.empty());uint64_t total=0;for(auto& t:d.tiles)total+=uint64_t(t.w)*t.h;require(total<=32000000);return d;}
};
}
