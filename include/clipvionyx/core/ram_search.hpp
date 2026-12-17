#pragma once
#include "store.hpp"
#include "search.hpp"
#include <atomic>

namespace clipvionyx::search {
// Pure RAM-only predicates. No Store, clipboard, filesystem or transport
// object is accepted. Match outcomes are IDs, never raw text in a result queue.
class RamFilter {
  const Query query;
  const Pattern needle,source;
public:
  explicit RamFilter(Query q):query(std::move(q)),needle(query.contains,false,query.strict_search),
    source(query.source,false,query.strict_search){}
  bool matches(Kind kind,const Event &e,const std::atomic_bool &cancel) const {
    if(cancel || query.pinned_only || e.payload.index()!=static_cast<std::size_t>(kind) ||
       (query.since && e.utc_ms<query.since) || (query.until && e.utc_ms>=query.until) ||
       !source.find(e.source,nullptr,&cancel)) return false;
    if(kind==Kind::text && query.min_chars){
      const auto &text=std::get<std::string>(e.payload);
      std::size_t pos=0;unsigned n=0;
      while(pos<text.size()&&n<query.min_chars&&!cancel){next(text,pos);++n;}
      if(n<query.min_chars) return false;
    }
    if(needle.find(e.source,nullptr,&cancel))return true;
    if(auto t=std::get_if<std::string>(&e.payload))return needle.find(*t,nullptr,&cancel);
    if(auto f=std::get_if<Files>(&e.payload)){
      for(auto &i:f->items) {
        if(cancel)return false;
        if(needle.find(i.path,nullptr,&cancel)||needle.find(i.name,nullptr,&cancel))return true;
      }
      return false;
    }
    return needle.find("一時画像",nullptr,&cancel);
  }
};
} // namespace clipvionyx::search
