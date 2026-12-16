#pragma once
#include "layout.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace clipvionyx::ui {
// A worker completion belongs to one view, not the currently visible window.
// Advancing the page cancels delivery and indexing, not the OS OCR thread.
struct Workspace {
  std::uint64_t epoch{};
  static constexpr int reading = 10, result = 11, canvas = 12, resize = 13, jpeg = 14;
  void leave() noexcept { ++epoch; }
  bool accepts(std::uint64_t ticket, int page, bool shown, bool closing) const {
    return ticket == epoch && page == reading && shown && !closing;
  }
};
inline std::optional<std::wstring> ocrCopy(std::wstring_view original,
                                            std::wstring_view draft, int choice) {
  if (original.empty() || choice < 0 || choice > 2 ||
      (choice && draft.find_first_not_of(L" \t\r\n　") == draft.npos))
    return {};
  if (choice == 2)
    return std::wstring(original) + L"\r\n\r\n" + std::wstring(draft);
  return std::wstring(choice ? draft : original);
}
} // namespace clipvionyx::ui
