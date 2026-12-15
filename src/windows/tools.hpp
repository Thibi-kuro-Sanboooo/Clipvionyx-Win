#pragma once
#include "media.hpp"
namespace clipvionyx {
bool ocrAvailable(bool);
std::wstring recognize(const Image &, bool);
Image transform(const Image &, int, const std::wstring &);
std::wstring colorText(std::wstring);
bool dragOut(HWND, const Payload &);
bool startup(bool enable, bool modify);
void backupData(const fs::path &, bool);
std::optional<Image> region(HWND, bool);
} // namespace clipvionyx
