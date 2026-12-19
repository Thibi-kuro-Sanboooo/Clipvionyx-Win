#include "tools.hpp"
#include "image_shelf_io.hpp"
#include <cmath>
#include "../core/assets.hpp"
#include "../core/processing.hpp"
#include <shlobj.h>
#include <wrl/client.h>
#include <sstream>
#include <windowsx.h>
#include <algorithm>
namespace clipvionyx {
using detail::require;
static fs::path exe() {
  wchar_t path[32768]{};
  GetModuleFileName(nullptr, path, 32768);
  return path;
}
bool dragOut(HWND hwnd, const Payload &payload) {
  Microsoft::WRL::ComPtr<IDataObject> object;
  if (FAILED(SHCreateDataObject(nullptr, 0, nullptr, nullptr,
                                IID_PPV_ARGS(&object))))
    return false;
  auto add = [&](CLIPFORMAT fmt, const void *data, size_t size) {
    FORMATETC format{fmt, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    medium.tymed = TYMED_HGLOBAL;
    medium.hGlobal = GlobalAlloc(GMEM_MOVEABLE, size);
    auto p = medium.hGlobal ? GlobalLock(medium.hGlobal) : nullptr;
    if (!p) {
      GlobalFree(medium.hGlobal);
      return false;
    }
    memcpy(p, data, size);
    GlobalUnlock(medium.hGlobal);
    if (SUCCEEDED(object->SetData(&format, &medium, TRUE)))
      return true;
    ReleaseStgMedium(&medium);
    return false;
  };
  if (auto s = std::get_if<std::string>(&payload)) {
    auto text = wide(*s);
    if (!add(CF_UNICODETEXT, text.c_str(), (text.size() + 1) * 2))
      return false;
  } else if (auto im = std::get_if<Image>(&payload)) {
    if(im->original){auto& o=*im->original;auto n=clipboard_name(o.ext);if(!n||!add(RegisterClipboardFormatW(n),o.bytes.data(),o.bytes.size()))return false;}
    else{auto bitmap = raster(*im);
    if (!add(CF_DIB, bitmap.bytes.data(), bitmap.bytes.size()))return false;}
  } else
    return false;
  DWORD effect = 0;
  return SHDoDragDrop(hwnd, object.Get(), nullptr, DROPEFFECT_COPY, &effect) ==
             DRAGDROP_S_DROP &&
         effect;
}
bool startup(bool enable, bool modify) {
  wchar_t folder[MAX_PATH]{};
  require(SHGetSpecialFolderPath(nullptr, folder, CSIDL_STARTUP, FALSE));
  auto path = fs::path(folder) / L"Clipvionyx.lnk";
  Microsoft::WRL::ComPtr<IShellLink> link;
  Microsoft::WRL::ComPtr<IPersistFile> file;
  require(
      SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(&link))) &&
      SUCCEEDED(link.As(&file)));
  if (fs::exists(path)) {
    wchar_t target[32768]{};
    require(SUCCEEDED(file->Load(path.c_str(), STGM_READ)) &&
            SUCCEEDED(link->GetPath(target, 32768, nullptr, SLGP_RAWPATH)) &&
            exe() == fs::path(target));
    if (modify && !enable) {
      fs::remove(path);
      return false;
    }
    return true;
  }
  if (modify && enable) {
    require(SUCCEEDED(link->SetPath(exe().c_str())) &&
            SUCCEEDED(file->Save(path.c_str(), TRUE)));
    return true;
  }
  return false;
}
namespace {
using ui::image_shelf::regular;
using ui::image_shelf::safeDirectory;
std::uint64_t treeBytes(const fs::path& path){
  require(safeDirectory(path),Error::denied);std::uint64_t n=0;
  for(const auto& item:fs::recursive_directory_iterator(path)) {
    auto attr=GetFileAttributesW(item.path().c_str());
    require(attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_REPARSE_POINT),Error::denied);
    if(!(attr&FILE_ATTRIBUTE_DIRECTORY)){
      auto size=item.file_size();require(size<=UINT64_MAX-n,Error::full);n+=size;
    }
  }
  return n;
}
}
std::vector<BackupGeneration> backupGenerations(const fs::path& base){
  require(safeDirectory(base),Error::denied);
  std::vector<BackupGeneration> out;
  for(const auto& e:fs::directory_iterator(base)){
    auto name=e.path().filename().wstring();auto t=generations::stamp(name);if(!t)continue;
    BackupGeneration row{name,*t,0,false};
    try{row.bytes=treeBytes(e.path());row.available=safeDirectory(e.path()/L"data") &&
      regular(GetFileAttributesW((e.path()/L"data"/L"clipboard.db").c_str()));}
    catch(...){/* Display inaccessible/reparse/incomplete entries as unavailable. */}
    out.push_back(row);
  }
  std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.time>b.time;});return out;
}
generations::Policy loadBackupPolicy(const fs::path& base){
  auto file=base/L"backup-limits.txt";auto a=GetFileAttributesW(file.c_str());
  if(a==INVALID_FILE_ATTRIBUTES){require(GetLastError()==ERROR_FILE_NOT_FOUND,Error::denied);return {};}
  require(regular(a),Error::denied);auto raw=load_file(file,64);
  auto parsed=generations::Policy::parse(std::string(raw.begin(),raw.end()));require(bool(parsed),Error::corrupt);return *parsed;
}
void backupData(const fs::path &dir, bool restore,const std::wstring& selected) {
  auto base=dir.parent_path();auto src=dir;require(safeDirectory(base)&&safeDirectory(dir),Error::denied);
  generations::Limits limits{};std::uint64_t existing=0,used=0;
  if(restore){
    std::wstring name=selected;
    if(name.empty()){
      auto rows=backupGenerations(base);
      auto it=std::find_if(rows.begin(),rows.end(),[](const auto& r){return r.available;});
      require(it!=rows.end(),Error::missing);name=it->name;
    }
    require(bool(generations::stamp(name)),Error::invalid);auto generation=base/name;
    require(safeDirectory(generation)&&safeDirectory(generation/L"data"),Error::denied);
    src=generation/L"data";
  }else{
    limits=loadBackupPolicy(base).limits();
    if(limits.count||limits.bytes){
      for(const auto& e:backupGenerations(base)){
        require(e.available&&e.bytes<=UINT64_MAX-used,Error::denied);++existing;used+=e.bytes;
      }
      require(limits.permits(existing,used,0),Error::full);
    }
  }
  require(regular(GetFileAttributesW((src/L"clipboard.db").c_str())),Error::denied);
  auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
  std::wstring stamp;fs::path temp;bool reserved=false;
  // Keep the existing timestamp convention, including back-to-back requests.
  // Atomic reservation and nonreplacing publish protect against collisions.
  for(int i=0;i<1000&&!reserved;i++){
    stamp=std::to_wstring(ms+i);
    if(fs::exists(base/(L"Backup-"+stamp)) || fs::exists(base/(L"Restored-"+stamp)))continue;
    temp=base/(L"pending-"+stamp);reserved=fs::create_directory(temp);
  }
  require(reserved,Error::busy);
  // This new private stage alone may be cleaned; never traverse an old
  // generation or remove an unrecognized linked/reparse tree.
  struct Stage{fs::path path;bool published=false;~Stage(){if(!published)try{
    (void)treeBytes(path);fs::remove_all(path);
  }catch(...){/* retained pending directory is not a generation */}}} stage{temp};
  auto dst = temp / L"data";
  fs::create_directory(dst);
  auto db = detail::connect(src / L"clipboard.db", SQLITE_OPEN_READONLY);
  detail::copy_db(db.get(), dst / L"clipboard.db");
  Library from(src,false), to(dst);
  auto snapshot = detail::connect(dst / L"clipboard.db", SQLITE_OPEN_READONLY);
  {
    detail::Statement q(snapshot.get(),
                        "SELECT DISTINCT file,format FROM assets JOIN history "
                        "ON history.id=assets.event");
    while (q.next()) {
      auto key = q.str();
      auto file = to.original(key);
      fs::create_directories(file.parent_path());
      if (!fs::exists(file))
        fs::copy_file(from.original(key), file);
      to.get(key, Encoding(q.num(1)));
    }
  }
  require(!detail::Statement(snapshot.get(),"PRAGMA foreign_key_check").next(),Error::corrupt);
  snapshot.reset();db.reset();
  for(auto n:{L"preferences.txt", L"exclude.txt", L"backup-limits.txt"}){
    auto file=src.parent_path()/n;auto a=GetFileAttributesW(file.c_str());
    if(a==INVALID_FILE_ATTRIBUTES){require(GetLastError()==ERROR_FILE_NOT_FOUND,Error::io);continue;}
    require(regular(a),Error::denied);fs::copy_file(file,temp/n);
  }
  (void)loadBackupPolicy(temp);
  auto shelf = src.parent_path() / L"ImageSnippets";
  if (fs::exists(shelf)) {
    require(!(GetFileAttributes(shelf.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
    fs::create_directory(temp / L"ImageSnippets");
    // Same snapshot slot as shelf edits; do not lose label metadata on restore.
    for (const auto name:{ui::image_shelf::fileName,ui::image_shelf::orderFile}) {
    const auto meta=shelf / name;
    const auto metaAttributes=GetFileAttributesW(meta.c_str());
    if (metaAttributes!=INVALID_FILE_ATTRIBUTES) {
      require(ui::image_shelf::regular(metaAttributes),Error::denied);
      fs::copy_file(meta,temp / L"ImageSnippets" / name);
    } else {
      require(GetLastError()==ERROR_FILE_NOT_FOUND,Error::io);
    }
    }
    for (auto &e : fs::directory_iterator(shelf))
      if (e.path().extension() == L".png" && e.is_regular_file()) {
        require(!(GetFileAttributes(e.path().c_str()) &
                  FILE_ATTRIBUTE_REPARSE_POINT));
        fs::copy_file(e.path(), temp / L"ImageSnippets" / e.path().filename());
      }
  }
  if(fs::exists(temp/L"ImageSnippets")){
    auto dir=temp/L"ImageSnippets";
    require(ui::image_shelf::readCatalog(dir).has_value()&&ui::image_shelf::readOrder(dir).has_value(),Error::corrupt);
  }
  if(!restore && limits.bytes)require(limits.permits(existing,used,treeBytes(temp)),Error::full);
  if (restore)
    fs::copy_file(exe(), temp / L"Clipvionyx.exe");
  auto final=base/((restore?L"Restored-":L"Backup-")+stamp);
  require(MoveFileExW(temp.c_str(),final.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,Error::io);
  stage.published=true;
}
std::wstring colorText(std::wstring text) {
  detail::Pixel p{};
  if (text.starts_with(L"#"))
    p = std::get<1>(detail::parse_hex(utf8(text)));
  else {
    for (auto &c : text)
      if (c == ',' || c == '(' || c == ')')
        c = ' ';
    if (text.starts_with(L"rgb"))
      text.erase(0, 3);
    std::wistringstream in(text);
    for (int i = 0; i < 3; ++i) {
      int n = 0;
      require(bool(in >> n) && n >= 0 && n <= 255);
      p[i] = BYTE(n);
    }
  }
  return wide(detail::hex(p, false)) + L"\r\nrgb(" + std::to_wstring(p[0]) +
         L", " + std::to_wstring(p[1]) + L", " + std::to_wstring(p[2]) + L")";
}
Image transform(const Image &src, int op, const std::wstring &arg) {
  auto im = raster(src);
  int w = im.width, h = im.height;
  std::wistringstream in(arg);
  int x = 0, y = 0, a = w, b = h;
  if (op == 1) {
    require(bool(in >> a >> b));
  } else if (op == 5) {
    require(bool(in >> x >> y));
  } else
    require(bool(in >> x >> y >> a >> b));
  require(x >= 0 && y >= 0 && x < w && y < h);
  if (op == 4)
    require((a || b) && a >= -x && b >= -y && a < w-x && b < h-y);
  else
    require(a > 0 && b > 0);
  if (op == 1 || op == 0) {
    auto out = dib32(a, b);
    int rw = op ? w : a, rh = op ? h : b;
    require(rw <= w - x && rh <= h - y);
    for (int j = 0; j < b; j++)
      for (int i = 0; i < a; i++)
        memcpy(out.bytes.data() + 40 + (j * a + i) * 4,
               im.bytes.data() + 40 +
                   ((y + 1LL * j * rh / b) * w + x + 1LL * i * rw / a) * 4,
               4);
    return out;
  }
  if (op != 5 && op != 4)
    require(a <= w - x && b <= h - y);
  auto data = im.bytes.data() + 40;
  if (op == 2) {
    for (int j = 0; j < b; j++)
      for (int i = 0; i < a; i++)
        if (i % 14 || j % 14)
          memcpy(data + 4 * ((y + j) * w + x + i),
                 data + 4 * ((y + j / 14 * 14) * w + x + i / 14 * 14), 4);
    return im;
  }
  HDC dc = CreateCompatibleDC(nullptr);
  void *bits = nullptr;
  auto bmp = CreateDIBSection(dc, (BITMAPINFO *)im.bytes.data(), DIB_RGB_COLORS,
                              &bits, nullptr, 0);
  if (!bmp) {
    DeleteDC(dc);
    throw Failure{Error::io};
  }
  auto old = SelectObject(dc, bmp);
  memcpy(bits, data, w * h * 4);
  auto pen = CreatePen(PS_SOLID, 4, RGB(231, 53, 68));
  auto prev = SelectObject(dc, pen);
  SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
  if (op == 3)
    Rectangle(dc, x, y, x + a, y + b);
  if (op == 4) {
    MoveToEx(dc, x, y, nullptr);
    LineTo(dc, x + a, y + b);
    const double length = std::hypot(double(a), double(b));
    const double scale = std::min(.45, 18./length);
    for (const int side : {-1, 1}) {
      MoveToEx(dc, x+a, y+b, nullptr);
      LineTo(dc, x+a-int(std::lround((a+side*b*.55)*scale)),
             y+b-int(std::lround((b-side*a*.55)*scale)));
    }
  }
  if (op == 5) {
    std::wstring s;
    if (in.peek() == L' ') in.get();
    std::getline(in, s);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(231, 53, 68));
    auto font = CreateFont(-26, 0, 0, 0, 700, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0,
                           0, L"Yu Gothic UI");
    auto prior = SelectObject(dc, font);
    TextOut(dc, x, y, s.c_str(), int(s.size()));
    SelectObject(dc, prior);
    DeleteObject(font);
  }
  GdiFlush();
  memcpy(data, bits, w * h * 4);
  SelectObject(dc, prev);
  DeleteObject(pen);
  SelectObject(dc, old);
  DeleteObject(bmp);
  DeleteDC(dc);
  return im;
}
struct Pick {
  POINT a{}, b{};
  bool color = false, started = false, done = false, cancel = false;
};
static LRESULT CALLBACK picker(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto state = (Pick *)GetWindowLongPtr(h, GWLP_USERDATA);
  if (!state)
    return DefWindowProc(h, m, w, l);
  POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
  if (m == WM_LBUTTONDOWN) {
    state->a = state->b = pt;
    state->started = true;
    SetCapture(h);
    return 0;
  }
  if (m == WM_MOUSEMOVE && state->started) {
    state->b = pt;
    InvalidateRect(h, nullptr, TRUE);
    return 0;
  }
  if (m == WM_LBUTTONUP && state->started) {
    state->b = pt;
    state->done = true;
    ReleaseCapture();
    return 0;
  }
  if ((m == WM_KEYDOWN && w == VK_ESCAPE) || m == WM_RBUTTONDOWN ||
      m == WM_CLOSE || m == WM_KILLFOCUS) {
    state->cancel = state->done = true;
    return 0;
  }
  if (m == WM_PAINT) {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(h, &ps);
    if (state->started)
      PatBlt(dc, state->a.x, state->a.y, state->b.x - state->a.x,
             state->b.y - state->a.y, WHITENESS);
    EndPaint(h, &ps);
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
std::optional<Image> region(HWND parent, bool color) {
  int left = GetSystemMetrics(SM_XVIRTUALSCREEN),
      top = GetSystemMetrics(SM_YVIRTUALSCREEN);
  WNDCLASS c{};
  c.lpfnWndProc = picker;
  c.lpszClassName = L"ClipvionyxArea";
  c.hInstance = GetModuleHandle(nullptr);
  c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
  c.hCursor = LoadCursor(nullptr, IDC_CROSS);
  RegisterClass(&c);
  auto h = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                          c.lpszClassName, L"", WS_POPUP, left, top,
                          GetSystemMetrics(SM_CXVIRTUALSCREEN),
                          GetSystemMetrics(SM_CYVIRTUALSCREEN), nullptr,
                          nullptr, c.hInstance, nullptr);
  require(h != nullptr);
  Pick state;
  SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)&state);
  SetLayeredWindowAttributes(h, 0, 52, LWA_ALPHA);
  ShowWindow(parent, SW_HIDE);
  ShowWindow(h, SW_SHOW);
  SetForegroundWindow(h);
  SetFocus(h);
  MSG msg{};
  while (!state.done) {
    if (GetMessage(&msg, nullptr, 0, 0) <= 0) {
      state.cancel = true;
      PostQuitMessage(0);
      break;
    }
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  DestroyWindow(h);
  int x = left + std::min(state.a.x, state.b.x),
      y = top + std::min(state.a.y, state.b.y);
  int w = color ? 1 : abs(state.b.x - state.a.x),
      height = color ? 1 : abs(state.b.y - state.a.y);
  std::optional<Image> result;
  if (!state.cancel && w && height && 1LL * w * height < 32000000) {
    Sleep(65);
    auto im = dib32(w, height);
    auto screen = GetDC(nullptr);
    auto dc = CreateCompatibleDC(screen);
    void *bits = nullptr;
    auto bmp = CreateDIBSection(dc, (BITMAPINFO *)im.bytes.data(),
                                DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp) {
      auto old = SelectObject(dc, bmp);
      if (BitBlt(dc, 0, 0, w, height, screen, x, y, SRCCOPY)) {
        GdiFlush();
        memcpy(im.bytes.data() + 40, bits, 4 * w * height);
        result = std::move(im);
      }
      SelectObject(dc, old);
      DeleteObject(bmp);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
  }
  ShowWindow(parent, SW_SHOW);
  SetForegroundWindow(parent);
  return result;
}
} // namespace clipvionyx
