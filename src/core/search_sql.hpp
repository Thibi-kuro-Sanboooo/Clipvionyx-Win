#pragma once
#include <clipvionyx/core/search.hpp>
#include "database.hpp"

namespace clipvionyx::detail {
inline void matchSearch(sqlite3_context *ctx,int,sqlite3_value **v) noexcept {
  try {
    if(sqlite3_value_type(v[0])==SQLITE_NULL){sqlite3_result_int(ctx,0);return;}
    auto text=[](sqlite3_value *value)->std::string_view{
      const auto *s=sqlite3_value_text(value);
      if(!s) throw std::bad_alloc{};
      return {reinterpret_cast<const char *>(s),static_cast<size_t>(sqlite3_value_bytes(value))};
    };
    auto *cached=static_cast<const search::Pattern *>(sqlite3_get_auxdata(ctx,1));
    if(cached){sqlite3_result_int(ctx,cached->find(text(v[0])));return;}
    const bool compact=sqlite3_user_data(ctx)!=nullptr;
    auto p=std::make_unique<search::Pattern>(text(v[1]),compact);
    sqlite3_result_int(ctx,p->find(text(v[0])));
    // SQLite may immediately dispose of p; do not dereference it afterwards.
    sqlite3_set_auxdata(ctx,1,p.release(),[](void *v){delete static_cast<search::Pattern *>(v);});
  }catch(const std::bad_alloc&){sqlite3_result_error_nomem(ctx);}
   catch(...){sqlite3_result_error(ctx,"search failed",-1);}
}
inline void registerSearch(sqlite3 *db) {
  static const int compact=1;
  constexpr int flags=SQLITE_UTF8|SQLITE_DETERMINISTIC|SQLITE_DIRECTONLY;
  check(sqlite3_create_function_v2(db,"clip_match",2,flags,nullptr,matchSearch,nullptr,nullptr,nullptr));
  check(sqlite3_create_function_v2(db,"clip_ocr",2,flags,const_cast<int*>(&compact),matchSearch,nullptr,nullptr,nullptr));
}
} // namespace clipvionyx::detail
