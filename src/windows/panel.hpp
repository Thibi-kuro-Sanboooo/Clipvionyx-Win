#pragma once
#include <clipvionyx/core/store.hpp>
#include <functional>
#include <windows.h>
namespace clipvionyx {
std::wstring wide(std::string_view);
std::string utf8(std::wstring_view);
struct Entry {
  Id id;
  std::wstring title, note;
  std::shared_ptr<Image> image;
  bool pinned = false;
};
struct Panel {
  HWND hwnd{}, search{};
  int tab = 0, index = 0, first = 0, hover = -1, dpi = 96;
  bool dark = false, detail = false, lab = false;
  std::wstring status;
  std::vector<Entry> rows;
  std::function<void()> reload, hide, pause, viewport;
  std::function<void(int)>
      activate; // 0 paste, 1 copy, 2 pin, 3 delete, 4 save snippet
  void refresh();
  void select(int);
  int hit(int x, int y);
  bool key(int);
  bool render(HDC, int, int);
  void create();
  void show();
  int run();
};
constexpr int width = 524, height = 510, visible = 9;
constexpr wchar_t keys[] = L"1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ";
} // namespace clipvionyx
