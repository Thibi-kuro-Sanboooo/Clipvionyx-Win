#pragma once
#include "layout.hpp"
#include <clipvionyx/core/search.hpp>
#include <clipvionyx/core/calendar.hpp>
#include <cstdint>
#include <cmath>
#include <deque>
#include <memory>
#include <utility>
#include <optional>
#include <string>
#include <string_view>

namespace clipvionyx::ui {
// A worker completion belongs to one view, not the currently visible window.
// Advancing the page cancels delivery and indexing, not the OS OCR thread.
struct Workspace {
  std::uint64_t epoch{};
  static constexpr int reading = 10, result = 11, canvas = 12, resize = 13, jpeg = 14, retention = 15, comparison = 16, consent = 17, shortcut = 18, calendar = 19, shelfFilter = 20, shelfEdit = 21, dropReport = 22;
  void leave() noexcept { ++epoch; }
  bool accepts(std::uint64_t ticket, int page, bool shown, bool closing) const {
    return ticket == epoch && page == reading && shown && !closing;
  }
};
// Display only a small window around the first matching UTF-8 source byte. Never
// truncate the search index in SQLite or pass an entire document to DWrite.
inline std::string imageSummary(std::string_view full, std::string_view query, bool strict=false) {
  std::size_t hit=0;
  if(!query.empty()) search::Pattern(query,true,strict).find(full,&hit);
  auto first=(hit!=full.npos && hit>12) ? hit-12 : 0;
  while (first>0 && (static_cast<unsigned char>(full[first])&0xc0)==0x80) --first;
  auto end=std::min(first+240,full.size());
  while (end<full.size() && (static_cast<unsigned char>(full[end])&0xc0)==0x80) --end;
  std::string text=first ? "…" : "";
  text+=full.substr(first,end-first);
  if (end<full.size()) text+="…";
  return text;
}
inline std::optional<std::wstring> ocrCopy(std::wstring_view original,
                                            std::wstring_view draft, int choice) {
  if (original.empty() || choice < 0 || choice > 2 ||
      (choice && draft.find_first_not_of(L" \t\r\n　") == draft.npos))
    return {};
  if (choice == 2)
    return std::wstring(original) + L"\r\n\r\n" + std::wstring(draft);
  return std::wstring(choice ? draft : original);
}
// Fit a thumbnail in the canvas, but project gestures onto original pixels.
// The far edge is inclusive at pointer up, even for right-to-left drags.
struct Pt { int x{}, y{}; };
struct Projection {
  double left, top, w, h;
  int pixelsX, pixelsY;
  bool contains(Pt p) const {
    return p.x >= left && p.y >= top && p.x < left+w && p.y < top+h;
  }
  Pt pixel(Pt p) const {
    return {int(std::clamp((p.x-left)*pixelsX/w, 0., double(pixelsX-1))),
            int(std::clamp((p.y-top)*pixelsY/h, 0., double(pixelsY-1)))};
  }
  static Projection fit(Box b, int x, int y) {
    const double k = std::min(double(b.w)/x, double(b.h)/y);
    return {b.x+(b.w-x*k)*.5, b.y+(b.h-y*k)*.5, x*k, y*k, x, y};
  }
};
struct Drag {
  Pt start, end;
  Box area() const {
    return {std::min(start.x,end.x), std::min(start.y,end.y),
            1+std::abs(start.x-end.x), 1+std::abs(start.y-end.y)};
  }
};
// Zero is a deliberate "no limit", never a parse-failure fallback.
inline std::optional<std::uint64_t> retentionValue(std::wstring_view s) {
  if (s.empty() || s.size()>19) return {};
  std::uint64_t n=0;
  for (auto c : s) {
    if (c<L'0' || c>L'9') return {};
    const auto digit=std::uint64_t(c-L'0');
    if (n > (std::uint64_t(INT64_MAX)-digit)/10) return {};
    n = 10*n + digit;
  }
  return n;
}
inline std::optional<int> number(std::wstring_view s, int maxValue) {
  if (s.empty()) return {};
  int n = 0;
  for (auto c : s) {
    if (c < L'0' || c > L'9' || n > maxValue/10) return {};
    n = 10*n + int(c-L'0');
    if (n > maxValue) return {};
  }
  return n>0 ? std::optional<int>(n) : std::nullopt;
}
template<class T> struct Undo {
  // Store immutable snapshots by reference. Keep the source separate
  // and restrict previous working frames to 128 MiB in total.
  std::shared_ptr<T> original;
  std::deque<std::shared_ptr<T>> frames;
  void keep(const std::shared_ptr<T> &previous) {
    if (!original) { original = previous; return; }
    frames.push_back(previous);
    size_t total = 0;
    for (auto &f : frames) total += f->bytes.size();
    while (!frames.empty() && (total > 128u * 1024 * 1024 || frames.size() > 16)) {
      total -= frames.front()->bytes.size();
      frames.pop_front();
    }
  }
  std::shared_ptr<T> pop() {
    if (frames.empty()) return std::exchange(original, {});
    auto result = std::move(frames.back());
    frames.pop_back();
    return result;
  }
  void clear() { frames.clear(); original.reset(); }
};
} // namespace clipvionyx::ui
