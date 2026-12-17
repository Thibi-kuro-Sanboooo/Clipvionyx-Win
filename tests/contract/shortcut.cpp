#include "../../src/windows/shortcut.hpp"
#include <iostream>
#include <map>
using namespace clipvionyx::ui;
#define CHECK(x) do {if (!(x)) {std::cerr<<__LINE__<<": " #x "\n"; return 1;}} while (false)
int main() {
  for (auto bad:{"","A","Ctrl+V","Ctrl+Ctrl+V","Alt+Shift+", "Ctrl++Shift+V",
                 "Win+Shift+V","Ctrl+Alt+F12","Alt+Shift+F0","Ctrl+Alt+F01","Ctrl+Shift+F 1",
                 "CTRL+SHift+AA","Ctrl+Alt+😀","Ctrl+A+Alt","Ctrl+Alt+\tV","Ctrl+Alt+P\n"})
    CHECK(!Shortcut::parse(bad));
  CHECK(Shortcut::parse(" alT + CtRL + v ")==Shortcut::preset(0));
  for(int n=0;n<3;++n) {
    auto preset=Shortcut::preset(n);
    CHECK(preset.legacy()==n);
    for(auto invalid:{"", "index-on", "index-on !", "index-on Ctrl+Alt+V more", "1","on Ctrl+Alt+V"}) {
      std::istringstream input(invalid);
      auto loaded=Extensions::load(input,n);
      CHECK(!loaded.autoIndex && loaded.call==preset);
    }
  }
  int count=0;
  for(unsigned mask : {3,5,6,7}) for(unsigned key=48;key<=122;++key) {
    if((key>57 && key<65) || (key>90 && key<112)) continue;
    Shortcut call{mask,key};
    CHECK(Shortcut::parse(call.name())==call);
    for(bool enabled:{false,true}) {
      std::istringstream stream(Extensions{call,enabled}.save());
      auto loaded=Extensions::load(stream,call.legacy());
      CHECK(loaded.autoIndex==enabled && loaded.call==call);
    }
    ++count;
  }
  CHECK(count==188);
  Binding state{Shortcut::preset(1),1};
  std::map<int,Shortcut> system{{1,state.value}};
  bool occupied=true, diskFull=false;
  int writes=0;
  auto change=[&](Shortcut key){
    return state.change(key,[&](int slot,Shortcut candidate){
      return !occupied && system.emplace(slot,candidate).second;
    },[&]{
      if (diskFull) throw 1;
      if (system.size()!=2) throw 2;
      ++writes;
    },[&](int slot){return system.erase(slot)==1;});
  };
  const auto before=state.value;
  const auto next=*Shortcut::parse("Ctrl+Alt+T");
  CHECK(change(next)==Switch::busy);
  CHECK(system.size()==1 && system.at(1)==before && state.value==before && !writes);
  occupied=false; diskFull=true;
  CHECK(change(next)==Switch::saveFailure);
  CHECK(system.size()==1 && system.at(1)==before && state.active==1 && state.value==before);
  diskFull=false;
  CHECK(change(next)==Switch::ready && state.active==2 && writes==1);
  CHECK(system.size()==1 && system.at(2)==next);
  CHECK(!state.matches(1,before.mods,before.key) && state.matches(2,next.mods,next.key));
  CHECK(change(next)==Switch::ready && writes==1);
  CHECK(change(Shortcut::preset(2))==Switch::ready && writes==2 && system.size()==1);
  CHECK(!state.matches(1,before.mods,before.key) && state.matches(1,3|0x4000,'B'));
  CHECK(!state.matches(1,3,'Z') && !state.matches(1,6,'B'));
  for(bool diskFails:{false,true}) {
    Binding pair{before,1};
    int binds=0, saved=0;
    bool releaseOk=false;
    auto swap=[&](Shortcut candidate) {
      return pair.change(candidate,
        [&](int,Shortcut){ ++binds; return true; },
        [&]{ if(diskFails) throw 1; ++saved; },
        [&](int){ return releaseOk; });
    };
    CHECK(swap(next)==(diskFails?Switch::rollbackReleaseFailed:Switch::savedReleaseFailed));
    CHECK(pair.active==(diskFails?1:2) && pair.pendingRelease==(diskFails?2:1));
    CHECK(pair.value==(diskFails?before:next) && binds==1 && saved==!diskFails);
    CHECK(swap(Shortcut::preset(2))==Switch::blocked && binds==1);
    releaseOk=true;
    CHECK(swap(pair.value)==Switch::ready && pair.pendingRelease==0 && binds==1);
  }
  std::cout<<count<<" shortcut combinations, preference and rollback paths passed\n";
}
