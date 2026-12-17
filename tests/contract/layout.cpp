#include "../../src/windows/workspace.hpp"
#include <array>
#include <iostream>

using namespace clipvionyx::ui;
constexpr bool separate(Box a, Box b) {
  return a.x+a.w <= b.x || b.x+b.w <= a.x ||
         a.y+a.h <= b.y || b.y+b.h <= a.y;
}
bool validate(Layout g, int step) {
  auto inside = [&](Box b) {
    return b.x >= 0 && b.y >= 0 && b.w > 0 && b.h > 0 &&
           b.x+b.w <= g.width && b.y+b.h <= g.height;
  };
  if (!separate(g.monitor(), g.close()) || !inside(g.settings()))
    return false;
  for (int i=0; i<4; ++i) {
    if (!inside(g.tab(i)) || !separate(g.settings(), g.tab(i)))
      return false;
    if (i && !separate(g.tab(i), g.tab(i-1)))
      return false;
  }
  if (g.lines(step) < 5 || !inside(g.row(0,step)))
    return false;
  auto tail = g.row(g.lines(step)-1,step);
  if (tail.y+tail.h > g.bar()-4)
    return false;
  for (int i=0; i<14; ++i) {
    auto b = g.option(i);
    if (!inside(b) || b.h < 45 || b.y+b.h > g.height-35)
      return false;
    for (int j=0; j<i; ++j)
      if (!separate(b, g.option(j))) return false;
  }
  for (int count=2; count<=5; ++count)
    for (int i=0; i<count; ++i)
      for (int tier=0; tier<=1; ++tier) {
        auto b = g.action(i,count,tier);
        if (!inside(b) || b.w < 90 || b.y+b.h > g.height-35 ||
            (i && !separate(b, g.action(i-1,count,tier))))
          return false;
      }
  // Confirmation must not appear on the same mouse location as the first click.
  if (!separate(g.action(2,4,0),g.action(1,2,1))) return false;
  if (!separate(g.option(1),g.action(1,2,0)) || g.bar() < 360) return false;
  auto shortcut=g.field(Workspace::shortcut,0);
  if(!inside(shortcut) || shortcut.w<400 || shortcut.y<140 || shortcut.y+shortcut.h>=200) return false;
  for (int page : {2,3,4,5,7,8,9,Workspace::comparison}) {
    auto b = g.field(page,2);
    if (!inside(b) || b.y+b.h > g.bar() - 12 || b.h < 165)
      return false;
    if (page == 2 && (!separate(g.field(page,0),g.field(page,1)) ||
                      !separate(g.field(page,0),b)))
      return false;
  }
  for(int i=0;i<5;++i) {
    auto box=g.field(Workspace::retention,i);
    if(!inside(box) || box.y<125 || box.y+box.h+5>=g.bar() ||
       (i && box.y-g.field(Workspace::retention,i-1).y<36)) return false;
  }
  const auto canvas = g.canvas();
  if (!inside(canvas) || canvas.h < 200 || canvas.y < 140 ||
      !separate(canvas,g.action(0,4,0))) return false;
  const auto w = g.field(Workspace::resize, 0), h = g.field(Workspace::resize, 1);
  if (!inside(w) || !inside(h) || !separate(w,h)) return false;
  for (auto [x,y] : std::array<Pt,5>{{{320,160},{4000,3000},{1,1},{50,1000},{9,6}}}) {
    auto v = Projection::fit(canvas,x,y);
    const auto tail = v.pixel({canvas.x+canvas.w+100,canvas.y+canvas.h+100});
    const auto head = v.pixel({-1,-1});
    if (head.x || head.y || tail.x != x-1 || tail.y != y-1) return false;
    const auto bounds = Drag{tail,head}.area();
    if (bounds.x || bounds.y || bounds.w != x || bounds.h != y) return false;
  }
  auto a = g.field(Workspace::result, 2), b = g.field(Workspace::result, 3);
  if (!inside(a) || !inside(b) || !separate(a,b) || a.y+a.h+35>b.y ||
      b.y+b.h+8>g.bar() || a.h<85 || b.h<85) return false;
  return true;
}
int main() {
  using namespace clipvionyx::calendar;
  if(Month{2024,2}.count()!=29 || Month{2025,2}.count()!=28 || Month{2026,12}.firstWeekday()!=2 ||
     localBounds({2025,2},29) || !localBounds({2024,2},29)) return 20;
  Month turn{2026,12};if(!turn.step(1) || turn.year!=2027 || turn.month!=1 || !turn.step(-1) || turn.month!=12) return 21;
  for(auto h:{484,584,656}){auto g=Layout::fit(1024,h+28);
    for(int i=0;i<42;++i){const auto b=g.calendarDay(i);
      if(b.x<0 || b.y<135 || b.x+b.w>g.width || b.y+b.h>=g.bar())return 22;}}
#ifdef __linux__
  if(!setenv("TZ","America/New_York",1)) {
    tzset();const auto spring=localBounds({2026,3},8),autumn=localBounds({2026,11},1);
    if(!spring || !autumn || spring->second-spring->first!=23*3600000LL ||
       autumn->second-autumn->first!=25*3600000LL) return 23;
  }
  if(!setenv("TZ","Pacific/Apia",1)) {
    tzset();const auto pre=localBounds({2011,12},29),post=localBounds({2011,12},31);
    if(!pre || !post || localBounds({2011,12},30) || pre->second!=post->first ||
       pre->second-pre->first!=86400000) return 24;
  }
#endif
  Workspace work;
  auto token = work.epoch;
  if (!work.accepts(token, Workspace::reading, true, false) ||
      work.accepts(token, Workspace::reading, false, false) ||
      work.accepts(token, Workspace::reading, true, true) ||
      work.accepts(token, Workspace::result, true, false)) return 2;
  work.leave();
  if (work.accepts(token, Workspace::reading, true, false)) return 3;
  if (ocrCopy(L"A",L"　",1) || ocrCopy(L"A",L"",2) ||
      ocrCopy(L"A",L"訳",0) != L"A" || ocrCopy(L"A",L"訳",1) != L"訳" ||
      ocrCopy(L"A",L"訳",2) != L"A\r\n\r\n訳") return 4;
  if (number(L"0",100) || number(L"-3",100) || number(L"12px",100) ||
      number(L"32000001",32000000) || number(L"21474836480000",32000000) ||
      number(L"100",100) != 100 || number(L"1",100) != 1) return 5;
  struct Frame { std::string bytes; int id; };
  Undo<Frame> u;
  for (int i=0;i<22;++i) u.keep(std::make_shared<Frame>(Frame{"test",i}));
  if (!u.original || u.original->id != 0 || u.frames.size()!=16) return 6;
  for (int i=21; i>=6; --i) if (u.pop()->id != i) return 7;
  if (u.pop()->id != 0 || u.pop()) return 8;
  if (retentionValue(L"0")!=0 || retentionValue(L"2500000000")!=2500000000ULL ||
      retentionValue(L"9223372036854775807")!=INT64_MAX || retentionValue(L"9223372036854775808") ||
      retentionValue(L"") || retentionValue(L"-1") || retentionValue(L"5x") ||
      retentionValue(L"5\\n")) return 9;
  std::string document;
  for(int i=0;i<40;++i) document+="画像📎ABC";
  if (imageSummary("PNG","")!="PNG" ||
      imageSummary(document+"Ｔ i\r\nＢ　Ｏ", "tibo").find("Ｔ i\r\nＢ　Ｏ")==std::string::npos ||
      imageSummary(document+"Ｔ i\r\nＢ　Ｏ", "tibo",true).find("Ｔ i\r\nＢ　Ｏ")!=std::string::npos ||
      imageSummary(document+"検査文","検査文").find("検査文")==std::string::npos ||
      imageSummary(document,"missing").size()>243 ||
      imageSummary(std::string(239,'x')+"📎","")!=std::string(239,'x')+"…") return 10;
  int cases = 0;
  for (int dpi : {96,120,144,192})
    for (int w : {800,1024,1280,1366,1920,2560,3840})
      for (int h : {600,720,768,900,1080,1440,2160})
        for (int step=32; step<=44; ++step) {
          int fit = std::min({dpi, w * 96 / 524, h * 96 / 484});
          auto g = Layout::fit(w * 96 / fit, h * 96 / fit);
          if (!validate(g, step) || g.width * fit > w * 96 ||
              g.height * fit > h * 96) {
            std::cerr << w << 'x' << h << " dpi=" << dpi << " row=" << step << '\n';
            return 1;
          }
          ++cases;
        }
  std::cout << cases << " layout combinations verified (geometry only)\n";
}
