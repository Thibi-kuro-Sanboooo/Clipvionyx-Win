#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace clipvionyx::ui::image_shelf {

// Portable metadata only. Keys are exact UTF-8 names obtained by enumerating
// an existing .png, never trusted as paths. No changes to names or PNG bytes.
inline constexpr auto fileName = L"index-v1.tsv";
inline constexpr std::string_view magic = "Clipvionyx image shelf 1\n";
inline constexpr unsigned maxBytes = 1024 * 1024, maxRows = 4096, maxLabel = 240;
struct Labels {
  std::string name, group;
  bool operator==(const Labels&) const = default;
};
using Catalog = std::map<std::string, Labels, std::less<>>;
// Even a return to the same screen or same clipboard value is a new intent.
// The issued save has a frozen path; its UI acknowledgement is view-local.
struct Reply {
  std::uint64_t epoch;
  int generation;
  bool current(std::uint64_t now,int host,bool visible,bool closing,bool expectedView) const {
    return now==epoch && host==generation && visible && !closing && expectedView;
  }
};


inline bool field(std::string_view s, unsigned max) {
  if (s.size()>max) return false;
  for (size_t i=0; i<s.size();) {
    auto c=static_cast<unsigned char>(s[i++]);
    if (c<128) { if(c<32 || c==127) return false; continue; }
    if(c<0xc2 || c>0xf4) return false;
    const auto n=c<0xe0 ? 1u : c<0xf0 ? 2u : 3u;
    if (n>s.size()-i) return false;
    for(unsigned j=0; j<n; ++j) {
      auto d=static_cast<unsigned char>(s[i++]);
      if (d<0x80 || d>0xbf ||
          (!j && ((c==0xe0 && d<0xa0) || (c==0xed && d>=0xa0) ||
                  (c==0xf0 && d<0x90) || (c==0xf4 && d>=0x90))))
        return false;
    }
  }
  return true;
}
inline bool key(std::string_view s) {
  return s.size()>4 && s.ends_with(".png") && field(s,1024) &&
      s.find_first_of("\\/:*?\"<>|")==s.npos;
}
inline bool labels(const Labels &v) {
  return field(v.name,maxLabel) && field(v.group,maxLabel);
}
inline std::optional<Catalog> decode(std::string_view s) {
  if (s.size()>maxBytes || !s.starts_with(magic)) return {};
  s.remove_prefix(magic.size());
  Catalog result;
  while (!s.empty()) {
    auto end=s.find('\n');
    if (end==s.npos || result.size()>=maxRows) return {};
    auto line=s.substr(0,end);
    s.remove_prefix(end+1);
    const auto a=line.find('\t');
    if (a==line.npos) return {};
    const auto b=line.find('\t',a+1);
    if (b==line.npos) return {};
    auto k=line.substr(0,a);
    Labels v{std::string(line.substr(a+1,b-a-1)),std::string(line.substr(b+1))};
    if (!key(k) || !labels(v) || !result.emplace(k,std::move(v)).second) return {};
  }
  return result;
}
inline std::optional<std::string> encode(const Catalog &c) {
  if(c.size()>maxRows) return {};
  std::string out(magic);
  for (const auto &[k,v]:c) {
    if (!key(k) || !labels(v) || out.size()+k.size()+v.name.size()+v.group.size()+3>maxBytes)
      return {};
    out+=k; out+='\t'; out+=v.name; out+='\t'; out+=v.group; out+='\n';
  }
  return out;
}
inline bool update(Catalog &c, std::string_view target, const Labels &last, Labels v) {
  if (!key(target) || !labels(v)) return false;
  auto entry=c.find(target);
  if ((entry==c.end() ? Labels{} : entry->second)!=last) return false;
  if (v==Labels{}) {
    if (entry!=c.end()) c.erase(entry);
  } else if(entry!=c.end()) {
    entry->second=std::move(v);
  } else {
    if(c.size()>=maxRows) return false;
    c.emplace(target,std::move(v));
  }
  return true;
}
}
