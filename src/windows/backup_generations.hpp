#pragma once
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
namespace clipvionyx::generations {
// Old and new production archives use UTC Unix milliseconds. Never interpret a
// title, edited metadata, arbitrary directory name or path as a restore target.
inline std::optional<std::int64_t> stamp(std::wstring_view name) {
  if(!name.starts_with(L"Backup-") || name.size()!=20)return {};
  std::int64_t n=0;
  for(auto c:name.substr(7)){if(c<L'0'||c>L'9')return {};n=10*n+c-L'0';}
  return n;
}
struct Limits {
  std::uint64_t count{}, bytes{};
  bool permits(std::uint64_t n,std::uint64_t used,std::uint64_t next) const {
    return (!count || n<count) && (!bytes || (used<=bytes && next<=bytes-used));
  }
};
// Limits are admission controls; an older verified copy is never sacrificed.
inline constexpr std::uint64_t counts[]={0,3,5,10,20};
inline constexpr std::uint64_t sizesMiB[]={0,256,1024,4096,16384};
struct Policy { unsigned countIndex{},sizeIndex{};
  Limits limits() const { return {counts[countIndex],sizesMiB[sizeIndex]*1024*1024}; }
  static std::optional<Policy> parse(std::string_view s) {
    if(s.size()!=4 || s[0]<'0'||s[0]>'4'||s[1]!=' '||s[2]<'0'||s[2]>'4'||s[3]!='\n')return {};
    return Policy{unsigned(s[0]-'0'),unsigned(s[2]-'0')};
  }
  std::string encode() const {return std::to_string(countIndex)+" "+std::to_string(sizeIndex)+"\n";}
};
}
