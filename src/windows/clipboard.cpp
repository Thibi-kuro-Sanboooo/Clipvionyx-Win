#include "media.hpp"
#include <chrono>
#include <filesystem>
#include <shellapi.h>
#include <shlobj.h>
namespace clipvionyx {
constexpr size_t maximum = 128u * 1024 * 1024;
std::optional<Image> parse_image(std::span<const BYTE> b, Encoding enc) {
  if (b.size() > maximum)
    return {};
  DWORD w, h;
  if (enc == Encoding::png) {
    const BYTE sig[] = {137, 80, 78, 71, 13, 10, 26, 10,
                        0,   0,  0,  13, 73, 72, 68, 82};
    if (b.size() < 33 || memcmp(b.data(), sig, 16))
      return {};
    memcpy(&w, b.data() + 16, 4);
    memcpy(&h, b.data() + 20, 4);
    w = _byteswap_ulong(w);
    h = _byteswap_ulong(h);
  } else {
    BITMAPINFOHEADER d;
    if (b.size() < 40)
      return {};
    memcpy(&d, b.data(), 40);
    if (d.biWidth <= 0 || !d.biHeight || d.biHeight == LONG_MIN ||
        d.biPlanes != 1 ||
        (d.biSize != 40 && d.biSize != 108 && d.biSize != 124) ||
        (enc == Encoding::dib_v5 && d.biSize != 124) ||
        (d.biCompression != BI_RGB && d.biCompression != BI_BITFIELDS) ||
        (d.biBitCount != 24 && d.biBitCount != 32) || d.biClrUsed > 256)
      return {};
    w = d.biWidth;
    h = abs(d.biHeight);
    if (1ULL * w * h > 40000000)
      return {};
    auto stride = ((1ULL * w * d.biBitCount + 31) / 32) * 4;
    if (d.biSize + 4 * d.biClrUsed + stride * h +
            (d.biCompression == BI_BITFIELDS && d.biSize == 40 ? 12 : 0) >
        b.size())
      return {};
  }
  if (!w || !h || 1ULL * w * h > 40000000)
    return {};
  return Image{enc, w, h, {b.begin(), b.end()}};
}
struct Lock {
  HGLOBAL handle;
  BYTE *ptr;
  size_t len;
  explicit Lock(UINT format)
      : handle(GetClipboardData(format)),
        ptr(handle ? (BYTE *)GlobalLock(handle) : nullptr),
        len(ptr ? GlobalSize(handle) : 0) {}
  ~Lock() {
    if (ptr)
      GlobalUnlock(handle);
  }
  DWORD number() const {
    DWORD n = 0;
    if (len >= 4)
      memcpy(&n, ptr, 4);
    return n;
  }
};
struct Close {
  ~Close() { CloseClipboard(); }
};
static std::wstring source_name(HWND owner) {
  DWORD pid = 0;
  if (!GetWindowThreadProcessId(owner, &pid))
    return {};
  auto proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!proc)
    return {};
  wchar_t path[32768];
  DWORD len = 32768;
  bool ok = QueryFullProcessImageName(proc, 0, path, &len);
  CloseHandle(proc);
  return ok ? std::filesystem::path(path).filename().wstring() : L"";
}
Capture capture(HWND self, DWORD seq,
                const std::vector<std::wstring> &excluded) {
  using namespace std::chrono;
  if (!OpenClipboard(self))
    return Skip::busy;
  Close close;
  auto owner = GetClipboardOwner();
  if (seq != GetClipboardSequenceNumber())
    return Skip::changed;
  auto flag = RegisterClipboardFormat(L"CanIncludeInClipboardHistory");
  auto skip =
      RegisterClipboardFormat(L"ExcludeClipboardContentFromMonitorProcessing");
  if (!flag || !skip || owner == self || (owner && IsChild(self, owner)) ||
      IsClipboardFormatAvailable(skip) ||
      (IsClipboardFormatAvailable(flag) && Lock(flag).number() != 1))
    return Skip::ignored;
  auto source = source_name(owner);
  if (source.empty() && !excluded.empty())
    return Skip::ignored;
  for (auto &e : excluded)
    if (!_wcsicmp(e.c_str(), source.c_str()))
      return Skip::ignored;
  Event ev{duration_cast<milliseconds>(system_clock::now().time_since_epoch())
               .count(),
           seq,
           utf8(source),
           Origin::clipboard,
           {}};
  if (IsClipboardFormatAvailable(CF_HDROP)) {
    auto drop = (HDROP)GetClipboardData(CF_HDROP);
    if (!drop || GlobalSize(drop) > maximum)
      return Skip::invalid;
    auto n = DragQueryFile(drop, 0xffffffff, nullptr, 0);
    if (!n || n > 4096)
      return Skip::oversized;
    auto effect = RegisterClipboardFormat(L"Preferred DropEffect");
    DWORD op = effect && IsClipboardFormatAvailable(effect)
                   ? Lock(effect).number()
                   : 0;
    Files files{op == 1   ? Operation::copy
                : op == 2 ? Operation::cut
                          : Operation::unknown,
                {}};
    size_t total = 0;
    for (UINT i = 0; i < n; i++) {
      auto len = DragQueryFile(drop, i, nullptr, 0);
      if (!len || len > 32767 || (total += len) > 4000000)
        return Skip::oversized;
      std::wstring path(len + 1, 0);
      if (DragQueryFile(drop, i, path.data(), len + 1) != len)
        return Skip::invalid;
      path.resize(len);
      auto str = utf8(path);
      if (str.empty())
        return Skip::invalid;
      files.items.push_back({str, str.substr(str.find_last_of("/\\") + 1)});
    }
    ev.payload = std::move(files);
  } else {
    UINT png = RegisterClipboardFormat(L"PNG");
    bool found = false, has_image = false;
    for (UINT f : {png, UINT(CF_DIBV5), UINT(CF_DIB)}) {
      if (!f || !IsClipboardFormatAvailable(f))
        continue;
      has_image = true;
      Lock data(f);
      if (data.len > maximum)
        return Skip::oversized;
      auto image =
          parse_image({data.ptr, data.len}, f == png        ? Encoding::png
                                            : f == CF_DIBV5 ? Encoding::dib_v5
                                                            : Encoding::dib);
      if (image) {
        ev.payload = std::move(*image);
        found = true;
        break;
      }
    }
    if (!found) {
      if (has_image)
        return Skip::invalid;
      if (!IsClipboardFormatAvailable(CF_UNICODETEXT))
        return Skip::ignored;
      Lock data(CF_UNICODETEXT);
      if (data.len > 16 * 1024 * 1024)
        return Skip::oversized;
      if (data.len < 2)
        return Skip::invalid;
      auto s = (const wchar_t *)data.ptr;
      auto len = wcsnlen(s, data.len / 2);
      if (!len || len == data.len / 2)
        return Skip::invalid;
      auto str = utf8({s, len});
      if (str.empty())
        return Skip::invalid;
      ev.payload = std::move(str);
    }
  }
  if (GetClipboardSequenceNumber() != seq)
    return Skip::changed;
  return ev;
}
bool publish(HWND hwnd, const Payload &payload, DWORD *sequence, DWORD expected) {
  if (sequence)
    *sequence = 0;
  std::wstring s;
  const void *src;
  size_t n;
  UINT format;
  Bytes fallback;
  if (auto str = std::get_if<std::string>(&payload)) {
    s = wide(*str);
    if (s.empty() || s.find(L'\0') != s.npos)
      return false;
    src = s.c_str();
    n = (s.size() + 1) * 2;
    format = CF_UNICODETEXT;
  } else if (auto im = std::get_if<Image>(&payload)) {
    if (!parse_image(im->bytes, im->format))
      return false;
    if(im->original){const auto& o=*im->original;auto name=clipboard_name(o.ext);if(!name||o.bytes.empty())return false;
      format=RegisterClipboardFormatW(name);src=o.bytes.data();n=o.bytes.size();
      if(o.frames==1&&o.ext!="apng"&&o.ext!="ico"&&o.ext!="heic"&&o.ext!="avif"){try{fallback=raster(*im).bytes;}catch(...){return false;}}
    }else{
    format = im->format == Encoding::png      ? RegisterClipboardFormat(L"PNG")
             : im->format == Encoding::dib_v5 ? CF_DIBV5
                                              : CF_DIB;
    if (im->format == Encoding::png) {
      try {
        fallback = raster(*im).bytes;
      } catch (...) {
        return false;
      }
    }
    src = im->bytes.data();
    n = im->bytes.size();
    }
  } else
    return false;
  if (!format)
    return false;
  auto mem = GlobalAlloc(GMEM_MOVEABLE, n);
  auto dest = mem ? GlobalLock(mem) : nullptr;
  if (!dest) {
    GlobalFree(mem);
    return false;
  }
  memcpy(dest, src, n);
  GlobalUnlock(mem);
  if (OpenClipboard(hwnd)) {
    Close close;
    if ((!expected || expected == GetClipboardSequenceNumber()) &&
        EmptyClipboard() && SetClipboardData(format, mem)) {
      if (!fallback.empty()) {
        auto second = GlobalAlloc(GMEM_MOVEABLE, fallback.size());
        auto target = second ? GlobalLock(second) : nullptr;
        if (target) {
          memcpy(target, fallback.data(), fallback.size());
          GlobalUnlock(second);
          if (!SetClipboardData(CF_DIB, second))
            GlobalFree(second);
        } else if (second)
          GlobalFree(second);
      }
      // Bind the paste to what we published, before releasing ownership.
      if (sequence)
        *sequence = GetClipboardSequenceNumber();
      return true;
    }
  }
  GlobalFree(mem);
  return false;
}
bool publish_exported_file(HWND hwnd,const std::wstring& path,DWORD expected) {
  if(path.empty()||path.size()>32760||path.find(L'\0')!=path.npos)return false;
  const auto size=sizeof(DROPFILES)+(path.size()+2)*sizeof(wchar_t);
  auto mem=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,size);
  auto dest=mem?static_cast<DROPFILES*>(GlobalLock(mem)):nullptr;
  if(!dest){if(mem)GlobalFree(mem);return false;}
  dest->pFiles=sizeof(DROPFILES);dest->fWide=TRUE;memcpy(dest+1,path.data(),path.size()*sizeof(wchar_t));
  GlobalUnlock(mem);
  if(OpenClipboard(hwnd)){Close close;if(expected==GetClipboardSequenceNumber()&&EmptyClipboard()&&SetClipboardData(CF_HDROP,mem))return true;}
  GlobalFree(mem);return false;
}
Destination Destination::current() {
  Destination d;
  d.window = GetForegroundWindow();
  d.thread = GetWindowThreadProcessId(d.window, &d.process);
  GUITHREADINFO info{sizeof(info)};
  if (d.thread && GetGUIThreadInfo(d.thread, &info))
    d.focus = info.hwndFocus;
  return d;
}
bool Destination::paste(DWORD sequence) const {
  if (!window || !focus || process == GetCurrentProcessId() || !sequence)
    return false;
  DWORD pid = 0;
  if (GetWindowThreadProcessId(window, &pid) != thread || pid != process)
    return false;
  wchar_t name[128]{};
  if (!GetClassName(focus, name, 128))
    return false;
  if (!_wcsicmp(name, L"Edit") &&
      (GetWindowLongPtr(focus, GWL_STYLE) & ES_PASSWORD))
    return false;
  if (!SetForegroundWindow(window))
    return false;
  for (int k : {VK_SHIFT, VK_MENU, VK_CONTROL, VK_LWIN, VK_RWIN, 'V' + 0})
    if (GetAsyncKeyState(k) & 0x8000)
      return false;
  INPUT in[4]{};
  for (int i = 0; i < 4; i++) {
    in[i].type = INPUT_KEYBOARD;
    in[i].ki.wVk = i == 0 || i == 3 ? VK_CONTROL : 'V';
    in[i].ki.dwFlags = i >= 2 ? KEYEVENTF_KEYUP : 0;
  }
  auto now = current();
  if (now.window != window || now.process != process || now.focus != focus ||
      now.thread != thread || GetClipboardSequenceNumber() != sequence)
    return false;
  return SendInput(4, in, sizeof(INPUT)) == 4;
}
} // namespace clipvionyx
