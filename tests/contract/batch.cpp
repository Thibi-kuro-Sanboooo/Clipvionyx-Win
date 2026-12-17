#include "../../src/windows/batch.hpp"
#include <iostream>
#include <numeric>
#include <stdexcept>
using namespace clipvionyx;
using namespace clipvionyx::ui;
#define EXPECT(e) do { if (!(e)) throw std::runtime_error("batch failure: " #e); } while(false)
int main() {
  for (int t = 0; t != 3; ++t) {
    Batch::Ids page(36);
    std::iota(page.begin(),page.end(),101);
    for (auto &id : page) id *= 3;
    Batch b;
    b.enter(t);
    b.toggle(page[28]);
    const auto base = b.ids;
    for (int from=0; from<36; ++from)
      for (int to=0; to<36; ++to) {
        EXPECT(b.range(page,page[from],page[to],base));
        for(int i=0;i<36;++i)
          EXPECT(b.has(page[i]) == (i==28 || (i>=std::min(from,to)&&i<=std::max(from,to))));
        EXPECT(b.anchor==page[from] && b.tab==t);
      }
    EXPECT(!b.range(page,1,page[0]));
    b.all(page); EXPECT(b.ids==page);
    b.confirm=true;
    page.erase(page.begin()); page.push_back(841);
    b.reconcile(page);
    EXPECT(b.ids.size()==35 && !b.has(841) && !b.confirm && !b.anchor);
    b.clear(); b.toggle(-1); b.toggle(-2); b.toggle(-1);
    EXPECT(b.ids.size()==1 && b.has(-2));
    b.enter(3);
    EXPECT(!b.active() && b.ids.empty());
    for(int threshold:{3,6,9,12}) {
      EXPECT(motion(0,-threshold,threshold,t,false,false)==Motion::select);
      EXPECT(motion(threshold,0,threshold,t,false,false)==(t==2?Motion::cancel:Motion::send));
      EXPECT(motion(threshold,0,threshold,t,true,false)==Motion::select);
      EXPECT(motion(threshold,0,threshold,t,false,true)==Motion::select);
      EXPECT(motion(threshold-1,0,threshold,t,false,false)==Motion::click);
    }
  }
  std::cout << "36x36 bidirectional page ranges on all 3 tabs verified\n";
}

