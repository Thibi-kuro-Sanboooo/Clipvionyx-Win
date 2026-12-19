#pragma once
#include "panel.hpp"
#include <span>
namespace clipvionyx {
enum class Skip { ignored, busy, changed, invalid, oversized };
using Capture = std::variant<Skip, Event>;
std::optional<Image> parse_image(std::span<const BYTE>, Encoding);
Capture capture(HWND, DWORD, const std::vector<std::wstring> &);
bool publish(HWND, const Payload &, DWORD *sequence = nullptr,
             DWORD expected = 0);
bool publish_exported_file(HWND, const std::wstring&, DWORD expected);
struct Destination {
  HWND window{}, focus{};
  DWORD process{}, thread{};
  static Destination current();
  bool paste(DWORD sequence) const;
};
} // namespace clipvionyx
