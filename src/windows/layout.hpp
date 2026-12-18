#pragma once
#include <algorithm>
namespace clipvionyx::ui {
// Coordinates are DIPs, not pixels. One definition drives painting,
// hit testing, native edit bounds, viewport loading and pointer tests.
struct Box {
  int x, y, w, h;
  constexpr bool contains(int px, int py) const {
    return px >= x && px < x+w && py >= y && py < y+h;
  }
};
struct Layout {
  int width = 524, height = 584;
  static constexpr Layout fit(int workWidth, int workHeight) {
    return {std::clamp(workWidth * 2 / 5, 524, 688),
            std::clamp(workHeight - 28, 484, 656)};
  }
  constexpr int bar() const { return height - 109; }
  constexpr int content() const { return width - 32; }
  constexpr int lines(int step) const { return (bar() - 151) / step; }
  constexpr int tabWidth() const { return (width - 108) / 4; }
  constexpr Box tab(int index) const {
    const int pitch = tabWidth();
    return {index == 3 ? width - 16 - pitch + 4 : 16 + index * pitch,
            54, pitch - 4, 33};
  }
  constexpr Box settings() const { return {16 + tabWidth() * 3 + 4, 55, 64, 31}; }
  constexpr Box monitor() const { return {width - 132, 11, 76, 31}; }
  constexpr Box close() const { return {width - 54, 8, 42, 36}; }
  constexpr Box row(int i, int step) const { return {16, 145 + step * i, content(), step - 2}; }
  constexpr Box option(int i) const {
    const int pitch = (width - 24) / 2;
    const int heightPer = std::min(74, (height - 133) / 7);
    return {16 + (i % 2) * pitch, 96 + (i / 2) * heightPer, pitch - 8, heightPer - 3};
  }
  constexpr Box action(int index, int count, int tier) const {
    const int pitch = (width - 26) / count;
    return {16 + index * pitch, bar() + tier * 39, pitch - 6, 31};
  }
  constexpr Box calendarDay(int slot) const {
    const int pitch=content()/7;
    return {16+(slot%7)*pitch,150+(slot/7)*35,pitch-4,31};
  }
  constexpr Box canvas() const { return {22, 144, width - 44, bar() - 158}; }
  constexpr Box field(int page, int i) const {
    if (page == 18 || page == 20) return {32,155,width-64,26};
    if (page == 21) return {32,155 + 76*i,width-64,26};
    if (page == 15)
      return {width/2-8, 132+i*std::min(56,(bar()-129)/5),width-width/2-22,24};
    if (page == 13 || page == 14)
      return {24 + i * ((width-32)/2), 147, (width-32)/2-24, 24};
    if (page == 11) {
      const int slot = (bar() - 106) / 2;
      return {24, 127 + (i == 3 ? slot : 0), width - 49, slot - 38};
    }
    if (i == 0)
      return {24, 130, width - 246, 24};
    if (i == 1)
      return {width - 200, 130, 174, 24};
    const int y = page == 2 ? 180 : 111;
    return {24, y, width - 49, bar() - y - 24};
  }
};
struct Palette {
  unsigned bg, surface, soft, fg, muted, accent, tint, warn, good, quiet, hover;
  static constexpr Palette theme(bool dark) {
    if (dark)
      return {0x0a1220, 0x111e30, 0x1b2c43, 0xf1f5fc, 0xa5b7ce, 0x89b8ff,
              0x284c78, 0xffabba, 0x81dfbb, 0x8296b0, 0x293f5d};
    return {0xf3f6fa, 0xffffff, 0xe4ebf3, 0x142234, 0x445b72, 0x165bac,
            0xd9eaff, 0xa02d43, 0x007261, 0x52677e, 0xeaf1fb};
  }
};
} // namespace clipvionyx::ui
