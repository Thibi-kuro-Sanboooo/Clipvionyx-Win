#pragma once
#include <chrono>
#include <array>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <optional>
#include <utility>

namespace clipvionyx::calendar {
using namespace std::chrono;
struct Month {
  int year=2000, month=1;
  year_month value() const {return std::chrono::year{year}/unsigned(month);}
  bool ok() const {return year>=1971 && year<=2998 && month>=1 && month<=12;}
  int count() const {return ok()?static_cast<unsigned>((value()/last).day()):0;}
  int firstWeekday() const {return ok()?weekday{sys_days{value()/1}}.c_encoding():0;}
  bool step(int delta) {
    if(!ok() || (delta!=-1 && delta!=1)) return false;
    const auto v=value()+months{delta}; Month next{int(v.year()),int(unsigned(v.month()))};
    if(!next.ok()) return false;
    *this=next;return true;
  }
};
// Interpret both boundaries independently using the OS local time zone.
// Never add 86,400 seconds: on DST transitions a local day is not always 24h.
inline std::optional<std::pair<std::int64_t,std::int64_t>> localBounds(Month m,int day) {
  if(!m.ok() || day<1 || day>m.count()) return {};
  auto start=m.value()/unsigned(day);
  auto finish=year_month_day{sys_days{start}+days{1}};
  auto local=[](year_month_day date)->std::time_t{
    std::tm t{};t.tm_year=int(date.year())-1900;t.tm_mon=int(unsigned(date.month()))-1;
    t.tm_mday=int(unsigned(date.day()));t.tm_isdst=-1;
    const auto stamp=std::mktime(&t);
    if(stamp==std::time_t(-1) || t.tm_year+1900!=int(date.year()) ||
       t.tm_mon+1!=int(unsigned(date.month())) || t.tm_mday!=int(unsigned(date.day()))) return -1;
    return stamp;
  };
  const auto a=local(start);
  if(a<0) return {};
  auto b=local(finish);
  // A civil-date jump (e.g. Apia 2011-12-30) doesn't delete the day
  // immediately before it. Its end is the next existing local midnight.
  if(b<0) b=local(year_month_day{sys_days{finish}+days{1}});

  if(a<0 || b<=a) return {};
  return std::pair<std::int64_t,std::int64_t>{std::int64_t(a)*1000,std::int64_t(b)*1000};
}
using Counts=std::array<std::uint64_t,32>;
struct Bucket { std::int64_t start,end; int day; };
struct MonthRange {
 std::vector<Bucket> days;
 explicit MonthRange(Month m) {for(int d=1;d<=m.count();++d)if(auto b=localBounds(m,d))days.push_back({b->first,b->second,d});}
 void add(Counts& c,std::int64_t stamp) const {
   auto i=std::upper_bound(days.begin(),days.end(),stamp,[](auto s,const Bucket& d){return s<d.start;});
   if(i!=days.begin()){--i;if(stamp<i->end)++c[i->day];}
 }
};
inline std::pair<Month,int> offset(Month m,int d,int delta){
 using namespace std::chrono;
 auto v=year_month_day{sys_days{m.value()/unsigned(d)}+days{delta}};
 return {{int(v.year()),int(unsigned(v.month()))},int(unsigned(v.day()))};
}
} // namespace clipvionyx::calendar
