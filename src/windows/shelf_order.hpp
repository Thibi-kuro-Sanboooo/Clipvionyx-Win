#pragma once
#include "image_shelf.hpp"
#include <algorithm>
#include <set>
#include <vector>

namespace clipvionyx::ui::image_shelf {
// Derived order and reversible removal are separate from old name/group data.
// PNGs are never renamed, moved or unlinked by these operations.
inline constexpr auto orderFile=L"order-v1.tsv";
inline constexpr std::string_view orderMagic="Clipvionyx image shelf order 1\n";
struct Slot {std::string id;bool removed{};bool operator==(const Slot&)const=default;};
using Order=std::vector<Slot>;
inline std::optional<Order> decodeOrder(std::string_view input) {
  if(input.size()>maxBytes || !input.starts_with(orderMagic))return {};
  input.remove_prefix(orderMagic.size());
  Order out;std::set<std::string,std::less<>> seen;
  while(!input.empty()){
    auto n=input.find('\n');
    if(n==input.npos || n<3 || input[1]!='\t' || (input[0]!='+' && input[0]!='-') || out.size()>=maxRows)return {};
    auto id=input.substr(2,n-2);
    if(!key(id) || !seen.emplace(id).second)return {};
    out.push_back({std::string(id),input[0]=='-'});input.remove_prefix(n+1);
  }
  return out;
}
inline std::optional<std::string> encodeOrder(const Order& order){
  if(order.size()>maxRows)return {};
  std::string out(orderMagic);std::set<std::string,std::less<>> seen;
  for(const auto& e:order){
    if(!key(e.id)||!seen.insert(e.id).second||out.size()+e.id.size()+3>maxBytes)return {};
    out+=e.removed?'-':'+';out+='\t';out+=e.id;out+='\n';
  }
  return out;
}
// New files appear in the legacy order. Missing old files are never followed
// or opened using index paths; mutation requires a fresh directory snapshot.
inline Order reconcileOrder(const Order& saved,const std::vector<std::string>& disk){
  std::set<std::string,std::greater<>> available(disk.begin(),disk.end());
  Order existing,out;
  for(const auto& e:saved)if(available.erase(e.id))existing.push_back(e);
  for(const auto& id:available)out.push_back({id,false});
  out.insert(out.end(),existing.begin(),existing.end());return out;
}
inline bool changeOrder(Order& order,std::string_view id,std::string_view neighbor,bool remove,bool restore){
  auto find=[&](auto key){return std::find_if(order.begin(),order.end(),[&](auto& e){return e.id==key;});};
  auto item=find(id); if(item==order.end() || item->removed!=restore || (restore&&remove))return false;
  if(remove || restore){item->removed=remove;return true;}
  auto other=find(neighbor);
  if(other==order.end()||other==item||other->removed)return false;
  std::iter_swap(item,other);return true;
}
}
