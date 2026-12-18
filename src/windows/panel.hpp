#pragma once
#include <clipvionyx/core/store.hpp>
#include <functional>
#include "workspace.hpp"
#include "batch.hpp"
#include <clipvionyx/core/runtime_policy.hpp>
#include <windows.h>
namespace clipvionyx {
std::wstring wide(std::string_view);
std::string utf8(std::wstring_view);
struct Entry {
  Id id;
  std::wstring title, note;
  std::shared_ptr<Image> image;
  bool pinned = false;
  std::wstring group;
};
struct Panel {
  HWND hwnd{}, search{};
  int tab = 0, index = 0, first = 0, dpi = 96;
  policy::Hit hover;
  std::optional<policy::Intent> press;
  std::uint64_t revision{};
  ui::Layout grid;
  bool dark = true, detail = false, lab = false;
  bool loading = false, monitored = false, hasError = false, ephemeral = false;
  std::wstring status, notice, heading;
  bool notices = true, autoHide = true, muting = false;
  int page = 0, focus = -1, fontSize = 15, step = 36;
  POINT pressed{};
  ui::Batch batch;
  std::optional<ui::RangeGesture> rangeGesture;
  ui::Batch::Ids visibleIds() const {
    ui::Batch::Ids out;
    for (const auto &e : rows) out.push_back(e.id);
    return out;
  }
  void cancelRange();
  void rangeTo(int);
  void batchChanged();
  bool pan = false;
  float zoom = 0, offsetX = 0, offsetY = 0;
  ui::Workspace workspace;
  calendar::Month visibleMonth;
  std::optional<calendar::Counts> calendarCounts;
  std::wstring dateFilterLabel;
  std::wstring ocrOrigin, translationStatus;
  bool editorMenu = false, copyKeys = false;
  std::shared_ptr<Image> canvasPreview;
  int pixelsX{}, pixelsY{}, brush{};
  std::optional<ui::Drag> drag;
  std::optional<ui::Drag> selection;
  ui::Projection projection() const {
    return ui::Projection::fit(grid.canvas(), pixelsX, pixelsY);
  }
  HWND fields[5]{};
  struct Button {
    int x, y, w, id;
    std::wstring title;
  };
  std::vector<Button> buttons;
  std::vector<std::pair<std::wstring, std::wstring>> options;
  std::function<void(int)> command;
  std::function<void()> remember;
  void notify(std::wstring);
  void layout();
  void form(int, std::wstring, std::wstring = L"", std::wstring = L"",
            std::wstring = L"");
  std::wstring field(int);
  void reset() {
    zoom = offsetX = offsetY = 0;
    focus = -1;
  }
  void action(int id);
  int lines() const { return grid.lines(step); }

  std::vector<Entry> rows;
  std::function<void()> reload, hide, pause, viewport;
  std::function<void(int)>
      activate; // 0 paste, 1 copy, 2 pin, 3 delete, 4 save snippet
  void refresh();
  void select(int);
  policy::Hit hit(int x, int y) const;
  Id selected() const {
    return index >= 0 && index < int(rows.size()) ? rows[index].id : Id{};
  }
  policy::Intent intent(policy::Hit h) const {
    Id id = selected();
    if (h.area == policy::Area::row)
      id = h.index >= 0 && h.index < int(rows.size()) ? rows[h.index].id : Id{};
    return {h, tab, page, detail, id, revision};
  }
  void invalidateTargets() {
    cancelRange();
    batch.confirm = false;
    ++revision;
    drag.reset();
    press.reset();
    hover = {};
    focus = -1;
    buttons.clear();
  }
  bool key(int);
  bool render(HDC, int, int);
  void create();
  void show();
  bool placing = false;
  void position(POINT anchor, int requestedDpi, bool reveal);
  int run();
};
constexpr wchar_t keys[] = L"1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ";
} // namespace clipvionyx
