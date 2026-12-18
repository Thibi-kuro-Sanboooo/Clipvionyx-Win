// Test-only clipboard provider. Never opens the interactive clipboard.
#include "media.hpp"
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <map>
namespace fixture {
std::map<UINT, HANDLE> formats;
bool busy = false;
HWND owner = nullptr;
BOOL open(HWND) { return !busy; }
BOOL close() { return TRUE; }
DWORD sequence() { return 45; }
HWND getOwner() { return owner; }
BOOL available(UINT f) { return formats.count(f) != 0; }
HANDLE get(UINT f) { return available(f) ? formats.at(f) : nullptr; }
HANDLE put(UINT f, HANDLE h) {
  formats[f] = h;
  return h;
}
BOOL clear() {
  for (auto [f, h] : formats)
    GlobalFree(h);
  formats.clear();
  return TRUE;
}
void add(UINT f, const void *data, size_t size) {
  auto h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
  auto p = GlobalLock(h);
  memcpy(p, data, size);
  GlobalUnlock(h);
  put(f, h);
}
} // namespace fixture
#define OpenClipboard fixture::open
#define CloseClipboard fixture::close
#define GetClipboardSequenceNumber fixture::sequence
#define GetClipboardOwner fixture::getOwner
#define IsClipboardFormatAvailable fixture::available
#define GetClipboardData fixture::get
#define SetClipboardData fixture::put
#define EmptyClipboard fixture::clear
#include "../../src/windows/clipboard.cpp"
#undef OpenClipboard
#undef CloseClipboard
#undef GetClipboardSequenceNumber
#undef GetClipboardOwner
#undef IsClipboardFormatAvailable
#undef GetClipboardData
#undef SetClipboardData
#undef EmptyClipboard
