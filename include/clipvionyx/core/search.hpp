#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace clipvionyx::search {
// No clipboard content is modified, retained or sent out. All offsets refer to
// input UTF-8 bytes; expansions and ignored spaces never become user data.
struct Range { char32_t first, last; int delta; };
struct Expansion { char32_t cp, out[3]; };
#include "search_casefold.inc"
inline bool whitespace(char32_t c) {
  return (c >= 9 && c <= 13) || c == 32 || c == 0x85 || c == 0xa0 ||
    c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
    c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
inline char32_t next(std::string_view s, std::size_t &i) {
  const auto lead = static_cast<unsigned char>(s[i++]);
  if (lead < 128) return lead;
  const int extra = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
  if (lead < 0xc2 || lead > 0xf4 || std::size_t(extra) > s.size()-i) return 0xfffd;
  char32_t cp = lead & ((1 << (6-extra)) - 1);
  for (int n=0;n<extra;++n) {
    const auto t=static_cast<unsigned char>(s[i]);
    if ((t & 0xc0) != 0x80) return 0xfffd;
    ++i; cp=(cp<<6)|(t&63);
  }
  return cp;
}
template<class F> inline bool emit(char32_t c, bool compact, F fn) {
  if (compact && whitespace(c)) return false;
  if (c>=0xff01 && c<=0xff5e) c-=0xfee0; // only full-width ASCII
  if (c<128) return fn(c>='A' && c<='Z' ? c+32 : c);
  if ((c>=0x3040 && c<=0x9fff) || (c>=0x1f300 && c<=0x1faff)) return fn(c);
  auto r=std::lower_bound(std::begin(folds),std::end(folds),c,
                          [](const Range &a,char32_t v){return a.last<v;});
  if (r!=std::end(folds) && r->first<=c) return fn(c+r->delta);
  auto e=std::lower_bound(std::begin(expanded),std::end(expanded),c,
                          [](const Expansion &a,char32_t v){return a.cp<v;});
  if (e!=std::end(expanded) && e->cp==c) {
    for (auto v:e->out) if (v && fn(v)) return true;
    return false;
  }
  return fn(c);
}
class Pattern {
  std::string literal;
  std::u32string scalars;
  std::vector<std::size_t> prefix;
  bool compact=false, direct=false;
public:
  Pattern(std::string_view q, bool removeOcrSpaces=false, bool strict=false)
      : literal(q),compact(removeOcrSpaces),direct(strict || q.empty()) {
    if(direct) return;
    bool japaneseLiteral=true;
    for(std::size_t i=0;i<q.size();) {
      const auto c=next(q,i);
      japaneseLiteral &= ((c>=0x3040 && c<=0x30ff) || (c>=0x3400 && c<=0x9fff));
      emit(c,compact,[&](char32_t v){scalars+=v;return false;});
    }
    // UCD 15.1 C/F mappings neither contain nor produce these kana/ideographs.
    // An OCR whitespace-only query must not degenerate to "match all".
    if((japaneseLiteral && !compact) || scalars.empty()){direct=true;return;}
    prefix.resize(scalars.size());
    for(std::size_t i=1,j=0;i<scalars.size();++i) {
      while(j && scalars[i]!=scalars[j]) j=prefix[j-1];
      if(scalars[i]==scalars[j]) ++j;
      prefix[i]=j;
    }
  }
  bool find(std::string_view s,std::size_t *start=nullptr,const std::atomic_bool *cancel=nullptr) const {
    if(cancel && cancel->load(std::memory_order_relaxed))return false;
    if(direct) {
      if(cancel && !literal.empty()){
        for(std::size_t off=0;off<s.size();off+=8192){
          if(cancel->load(std::memory_order_relaxed))return false;
          const auto end=std::min(s.size()-off,std::size_t(8192)+literal.size()-1);
          auto hit=s.substr(off,end).find(literal);
          if(hit!=s.npos){if(start)*start=off+hit;return true;}
        }
        return false;
      }
      auto hit=s.find(literal);
      if(start && hit!=s.npos) *start=hit;
      return hit!=s.npos;
    }
    std::size_t j=0,n=0;
    // Only the displayed OCR excerpt needs a source-position ring; SQLite
    // row scans don't allocate row-sized objects or copy potentially huge text.
    std::vector<std::size_t> offsets(start?scalars.size():0);
    std::size_t nextCheck=0;
    for(std::size_t i=0;i<s.size();) {
      if(cancel && i>=nextCheck){
        if(cancel->load(std::memory_order_relaxed))return false;
        nextCheck=i+8192;
      }
      auto at=i; auto c=next(s,i);
      if(emit(c,compact,[&](char32_t v){
        if(start){offsets[n]=at;if(++n==offsets.size()) n=0;}
        while(j && scalars[j]!=v) j=prefix[j-1];
        if(scalars[j]==v && ++j==scalars.size()){
          if(start) *start=offsets[n];
          return true;
        }
        return false;
      })) return true;
    }
    return false;
  }
};
} // namespace clipvionyx::search
