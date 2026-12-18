#pragma once
#include <clipvionyx/core/store.hpp>
#include <algorithm>
#include <optional>
#include <cstdlib>

namespace clipvionyx::ui {
// A selection never represents offsets or a hidden page. A range is rebuilt
// from the pre-gesture set, so reversing direction also shrinks the range.
struct Batch {
  using Ids = std::vector<Id>;
  int tab = -1;
  Id anchor = 0;
  Ids ids;
  bool confirm = false;
  // Only explicit paging of ordinary text carries positive stable ids. Hidden
  // selections are copy-only; no payload ever enters this model.
  Ids carried;
  size_t total() const {return ids.size()+carried.size();}
  bool carry() {
    if(tab!=0 || confirm || total()>512)return false;
    Ids merged=carried;
    for(auto id:ids) {
      if(id<=0)return false;
      if(std::find(merged.begin(),merged.end(),id)==merged.end())merged.push_back(id);
    }
    carried=std::move(merged);ids.clear();anchor=0;return true;
  }
  void arrive(const Ids& page) {
    reconcile(page);
    std::erase_if(carried,[&](Id id){
      if(std::find(page.begin(),page.end(),id)==page.end())return false;
      if(!has(id))ids.push_back(id);
      return true;
    });
  }
  bool active() const { return tab >= 0; }
  bool has(Id id) const { return std::find(ids.begin(),ids.end(),id) != ids.end(); }
  void enter(int page) {
    if (tab != page) { *this = {}; if (page >= 0 && page < 3) tab = page; }
  }
  void clear() { carried.clear(); ids.clear(); anchor = 0; confirm = false; }
  void toggle(Id id) {
    if (!active() || !id) return;
    confirm = false;
    anchor = id;
    auto it = std::find(ids.begin(), ids.end(), id);
    if (it != ids.end()) ids.erase(it); else ids.push_back(id);
  }
  void reconcile(const Ids &page) {
    confirm = false;
    auto absent = [&](Id id) { return std::find(page.begin(),page.end(),id) == page.end(); };
    std::erase_if(ids, absent);
    if (absent(anchor)) anchor = 0;
  }
  void all(const Ids &page) {
    if (!active()) return;
    ids = page; confirm = false;
    anchor = ids.empty() ? 0 : ids.front();
  }
  bool range(const Ids &page, Id from, Id to, const Ids &base = {}) {
    const auto a = std::find(page.begin(),page.end(),from);
    const auto b = std::find(page.begin(),page.end(),to);
    if (!active() || a == page.end() || b == page.end()) return false;
    ids = base; reconcile(page);
    anchor = from;
    for (auto i = std::min(a,b); i <= std::max(a,b); ++i)
      if (!has(*i)) ids.push_back(*i);
    return true;
  }
};
enum class Motion { click, select, send, cancel };
inline Motion motion(int dx,int dy,int threshold,int tab,bool batch,bool modifier) {
  const auto x=std::abs(dx), y=std::abs(dy);
  if (std::max(x,y) < threshold) return Motion::click;
  if (batch || modifier || (tab != 3 && y >= x)) return Motion::select;
  // File *metadata* must never initiate a drag of the original file.
  return tab == 2 ? Motion::cancel : Motion::send;
}
struct RangeGesture {
  Batch before;
  Id first{};
  bool additive{}, shift{}, moving{};
  int scroll{};
  Id start() const { return shift && before.anchor ? before.anchor : first; }
  Batch::Ids base() const { return additive ? before.ids : Batch::Ids{}; }
};
} // namespace clipvionyx::ui

