#include "../../src/windows/image_shelf.hpp"
#include "../../src/windows/layout.hpp"
#include "../../src/windows/workspace.hpp"
#include <iostream>

namespace shelf=clipvionyx::ui::image_shelf;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::cerr<<__LINE__<<'\n';return 1;} } while (false)
int main() {
  auto empty=shelf::decode(shelf::magic);
  CHECK(empty && empty->empty());
  CHECK(!shelf::decode(""));
  CHECK(!shelf::decode("Clipvionyx image shelf 2\n"));
  const auto base=std::string(shelf::magic);
  CHECK(!shelf::decode(base+"fixture.png\t名\tグループ")); // incomplete last row
  CHECK(!shelf::decode(base+"fixture.png\t名\t分類\t残り\n"));
  CHECK(!shelf::decode(base+"a.png\t\t\na.png\t\t\n"));
  for (auto bad : {"../outside.png","x/y.png","x\\y.png","C:inside.png","x.png:ads","x\t.png","n.jpg",".png"})
    CHECK(!shelf::key(bad));
  for (auto bad : {"\xc0\xaf","\xe0\x80\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xf0\x9f","\x7f","\x0a","\x09"})
    CHECK(!shelf::field(bad,shelf::maxLabel));
  CHECK(shelf::field("日本語📸",shelf::maxLabel));
  CHECK(!shelf::labels({std::string(241,'x'),""}));
  CHECK(shelf::labels({std::string(240,'x'),""}));
  shelf::Catalog c;
  CHECK(shelf::update(c,"画像 一.png",{},{"例", "作業"}));
  CHECK(shelf::update(c,"画像 二.png",{},{"例", "別分類"})); // duplicate labels are not duplicate keys
  CHECK(!shelf::update(c,"画像 一.png",{},{"競合", "保護"}));
  CHECK(c.at("画像 一.png").name=="例");
  CHECK(shelf::update(c,"画像 一.png",c.at("画像 一.png"),{}));
  CHECK(c.size()==1 && c.contains("画像 二.png"));
  auto serial=shelf::encode(c);
  CHECK(serial && shelf::decode(*serial)==c);
  CHECK(!shelf::decode(std::string(shelf::maxBytes+1,'x')));
  shelf::Catalog oversized;
  for (unsigned i=0;i<shelf::maxRows;++i)
    oversized.emplace(std::to_string(i)+".png",shelf::Labels{std::string(240,'x'),std::string(240,'y')});
  CHECK(!shelf::encode(oversized));
  CHECK(!shelf::update(oversized,"another.png",{},{"明示登録",""}));

  const shelf::Reply reply{4,2};
  CHECK(reply.current(4,2,true,false,true));
  CHECK(!reply.current(5,2,true,false,true)); // another list/filter, including A -> B -> A
  CHECK(!reply.current(4,3,true,false,true)); // hide and reopen
  CHECK(!reply.current(4,2,false,false,true));
  CHECK(!reply.current(4,2,true,true,true));
  CHECK(!reply.current(4,2,true,false,false));

  // Boundary cases for the actual layout: 4 commands + 8 images + 2 pager controls.
  using clipvionyx::ui::Layout;
  using clipvionyx::ui::Workspace;
  for (int w : {524,600,688}) for (int h : {484,584,656}) {
    Layout l{w,h};
    auto last=l.option(13);
    CHECK(last.x+last.w < w && last.y+last.h+25 < h);
    auto filter=l.field(Workspace::shelfFilter,0), name=l.field(Workspace::shelfEdit,0),
         group=l.field(Workspace::shelfEdit,1);
    CHECK(filter.y+filter.h < l.bar() && name.y+name.h+30 < group.y);
    CHECK(group.y+group.h < l.bar() && group.x+group.w < w);
  }
}
