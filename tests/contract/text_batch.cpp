#include "../../src/windows/text_batch.hpp"
#include "../../src/windows/layout.hpp"
#include <iostream>
#include <stdexcept>
using namespace clipvionyx;
using namespace clipvionyx::ui;
#define CHECK(x) do { if (!(x)) throw std::runtime_error("line " + std::to_string(__LINE__)); } while (false)
int main() {
  using A = TextAction;
  using E = TextError;
  using Ids = Batch::Ids;
  Batch b; b.enter(0);
  const Ids page{99,2,72,8,5};
  CHECK(!planText(b,page,A::down,false));
  b.ids={2,5,99};
  do {
    CHECK((planText(b,page,A::down,false)->ordered == Ids{99,2,5}));
    CHECK((planText(b,page,A::up,false)->ordered == Ids{5,2,99}));
    CHECK(!planText(b,page,A::compare,false));
  } while (std::next_permutation(b.ids.begin(),b.ids.end()));
  CHECK(!planText(b,page,A::up,true));
  CHECK(!planText(b,{99,2,5,5},A::up,false));
  CHECK(!planText(b,{99,2,8},A::up,false));
  CHECK(!planText(b,{99,2,5,-4},A::up,false));
  Batch thirtySix; thirtySix.enter(0);
  Ids all;
  for(int i=0; i<36; ++i) all.push_back(500-i);
  thirtySix.all(all);
  CHECK(planText(thirtySix,all,A::down,false)->ordered==all);
  all.push_back(1);
  CHECK(!planText(thirtySix,all,A::up,false));
  b.confirm=true;
  CHECK(!planText(b,page,A::down,false));
  b.confirm=false;
  b.tab=1; CHECK(!planText(b,page,A::up,false));
  b.tab=2; CHECK(!planText(b,page,A::up,false));
  b.tab=0;
  b.ids={5,5}; CHECK(!planText(b,page,A::down,false));
  b.ids={2,99};
  const auto original=planText(b,page,A::down,false);
  CHECK(original && original!=planText(b,{2,99,72,8,5},A::down,false));
  CHECK(original!=planText(b,{99,2,72,8},A::down,false));
  b.toggle(8); CHECK(original!=planText(b,page,A::down,false)); b.toggle(8);
  const TextTicket stamp{11,12,13,14};
  CHECK(stamp.current(stamp,A::down));
  CHECK(!stamp.current({11,12,13,15},A::down));
  CHECK(!stamp.current({12,12,13,14},A::down));
  CHECK(!stamp.current({11,13,13,14},A::up));
  CHECK(!stamp.current({11,12,14,14},A::compare));
  CHECK(stamp.current({11,12,13,15},A::compare));
  const TextTicket zero{11,12,13,0};
  CHECK(!zero.current(zero,A::up));
  auto read=[](Id id)->Result<Event> {
    return Event{1,0,"",Origin::clipboard,std::string(id==99?"α\n上":"下📎")};
  };
  CHECK(collectText(*original,read).value=="α\n上\r\n下📎");
  CHECK(collectText(*planText(b,page,A::up,false),read).value=="下📎\r\nα\n上");
  CHECK(collectText(*planText(b,page,A::compare,false),read).value=="-1  α\r\n-2  上\r\n+1  下📎");
  auto failure=collectText(*original,[&](Id id)->Result<Event> {
    if(id==2) return Failure{Error::missing};
    return read(id);
  });
  CHECK(failure.error==E::missing && failure.value.empty());
  Batch cross;cross.enter(0);cross.ids={80,99};
  CHECK(cross.carry() && cross.ids.empty() && cross.carried.size()==2);
  cross.arrive({70,69});cross.toggle(69);auto joined=planText(cross,{70,69},A::down,false);
  CHECK(joined && joined->ordered==Ids({99,80,69}));
  CHECK(planText(cross,{70,69},A::up,false)->ordered==Ids({69,80,99}));
  CHECK(!planText(cross,{70,69},A::down,true));
  CHECK(cross.carry());cross.arrive({99,80});cross.toggle(80);
  CHECK(cross.total()==2 && planText(cross,{99,80},A::compare,false)->ordered==Ids({99,69}));
  CHECK(collectText(*joined,[](Id)->Result<Event>{return Failure{Error::missing};}).error==E::missing);
  cross.clear();CHECK(!cross.total());
  for(int i=1;i<81;++i)cross.carried.push_back(i);
  auto many=planText(cross,{},A::down,false);CHECK(many && collectText(*many,read).error==E::ok);
  cross.enter(1);CHECK(!cross.total());
  auto second=[&](Payload content) {
    return collectText(*original,[&](Id id)->Result<Event>{
      return Event{1,0,"",Origin::clipboard,id==99 ? Payload{std::string("x")} : std::move(content)};
    });
  };
  CHECK(second(std::string{}).error==E::invalid);
  CHECK(second(std::string("a\0b",3)).error==E::invalid);
  CHECK(second(Files{}).error==E::invalid);
  CHECK(second(Image{}).error==E::invalid);
  CHECK(second(std::string(joinBytes-3,'x')).value.size()==joinBytes);
  CHECK(second(std::string(joinBytes-2,'x')).error==E::tooBig);
  CHECK(lineDiff("A\r\nB\rC","A\nB\nC").value.empty());
  CHECK(lineDiff("A\nB\nA","A\nA").value=="-2  B");
  CHECK(lineDiff("一\n二\n三","一\n四\n三").value=="-2  二\r\n+2  四");
  CHECK(lineDiff("A","A\n").value=="+2  ");
  CHECK(lineDiff("A\nB\nA","B\nA\nA").value=="-1  A\r\n+3  A");
  CHECK(lineDiff(" A","A").value=="-1   A\r\n+1  A");
  CHECK(lineDiff(std::string(diffBytes,'a'),"1").error==E::tooBig);
  CHECK(lineDiff(std::string(diffLines,'\n'),"").error==E::tooManyLines);
  const std::string full(diffLines-1,'\n');
  CHECK(lineDiff(full,full).value.empty());
  for(int width=524; width<=688; ++width) {
    Layout l{width,484};
    int right=0;
    for(int i=0; i<5; ++i) {
      const auto box=l.action(i,5,1);
      CHECK(box.x>=right+6 && box.w>=93 && box.x+box.w<=width-16);
      right=box.x+box.w;
    }
    for (int dpi : {96,120,144,192}) {
      auto px=[&](int dip) {return (dip*dpi+48)/96;};
      auto dip=[&](int pixel) {return (pixel*96+dpi/2)/dpi;};
      int end=0;
      for (int i=0; i<5; ++i) {
        auto box=l.action(i,5,1);
        CHECK(px(box.x)>end && box.contains(dip(px(box.x+box.w/2)),dip(px(box.y+15))));
        end=px(box.x+box.w);
      }
    }
    const auto field=l.field(16,2);
    CHECK(field.y>=90 && field.y+field.h<l.bar());
  }
  std::cout<<"Batch order, races, size limits, line diff and geometry passed\n";
}
