#include "panel.hpp"
#include <algorithm>
#include <d2d1.h>
#include <dwrite.h>
#include <imm.h>
#include <wincodec.h>
#include <windowsx.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
using namespace D2D1;
namespace clipvionyx {
std::wstring wide(std::string_view s) {
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(),
                              (int)s.size(), nullptr, 0);
  std::wstring r(n, 0);
  if (n)
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(),
                        r.data(), n);
  return r;
}
std::string utf8(std::wstring_view s) {
  int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(),
                              (int)s.size(), nullptr, 0, nullptr, nullptr);
  std::string r(n, 0);
  if (n)
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), (int)s.size(),
                        r.data(), n, nullptr, nullptr);
  return r;
}
static bool picture(ID2D1RenderTarget *rt, const Image &im, D2D1_RECT_F box) {
  if (im.bytes.empty() || im.bytes.size() > 128u * 1024 * 1024)
    return false;
  ComPtr<IWICImagingFactory> f;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapDecoder> dec;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICBitmapScaler> scale;
  ComPtr<IWICFormatConverter> cv;
  ComPtr<ID2D1Bitmap> bmp;
  auto data = im.bytes.data();
  DWORD len = (DWORD)im.bytes.size();
  std::vector<BYTE> file;
  if (im.format != Encoding::png) {
    if (len < 40)
      return false;
    BITMAPINFOHEADER h;
    memcpy(&h, data, 40);
    if (h.biSize > len || h.biClrUsed > 256)
      return false;
    DWORD colors = h.biClrUsed ? h.biClrUsed
                               : (h.biBitCount <= 8 ? 1u << h.biBitCount : 0);
    DWORD off = h.biSize + colors * 4 +
                (h.biSize == 40 && h.biCompression == BI_BITFIELDS ? 12 : 0);
    if (off >= len)
      return false;
    BITMAPFILEHEADER b{0x4d42, len + 14, 0, 0, off + 14};
    file.resize(len + 14);
    memcpy(file.data(), &b, 14);
    memcpy(file.data() + 14, data, len);
    len += 14;
    data = file.data();
  }
  UINT w = 0, h = 0;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                              CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) ||
      FAILED(f->CreateStream(&stream)) ||
      FAILED(stream->InitializeFromMemory(const_cast<BYTE *>(data), len)) ||
      FAILED(f->CreateDecoder(im.format == Encoding::png
                                  ? GUID_ContainerFormatPng
                                  : GUID_ContainerFormatBmp,
                              nullptr, &dec)) ||
      FAILED(dec->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand)) ||
      FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) ||
      !w || !h || 1ULL * w * h > 40000000)
    return false;
  float k = std::min((box.right - box.left) / w, (box.bottom - box.top) / h);
  float x = (box.left + box.right - w * k) / 2,
        y = (box.top + box.bottom - h * k) / 2;
  if (FAILED(f->CreateBitmapScaler(&scale)) ||
      FAILED(scale->Initialize(frame.Get(), std::max(1u, UINT(w * k)),
                               std::max(1u, UINT(h * k)),
                               WICBitmapInterpolationModeLinear)) ||
      FAILED(f->CreateFormatConverter(&cv)) ||
      FAILED(cv->Initialize(scale.Get(), GUID_WICPixelFormat32bppPBGRA,
                            WICBitmapDitherTypeNone, nullptr, 0,
                            WICBitmapPaletteTypeCustom)) ||
      FAILED(rt->CreateBitmapFromWicBitmap(cv.Get(), &bmp)))
    return false;
  rt->DrawBitmap(bmp.Get(), RectF(x, y, x + w * k, y + h * k));
  return true;
}
bool Panel::render(HDC dc, int w, int h) {
  ComPtr<ID2D1Factory> factory;
  ComPtr<IDWriteFactory> write;
  ComPtr<ID2D1DCRenderTarget> rt;
  ComPtr<ID2D1SolidColorBrush> ink;
  RECT bounds{0, 0, w, h};
  auto props = RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_SOFTWARE,
      PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
      float(dpi), float(dpi));
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                               factory.GetAddressOf())) ||
      FAILED(DWriteCreateFactory(
          DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
          reinterpret_cast<IUnknown **>(write.GetAddressOf()))) ||
      FAILED(factory->CreateDCRenderTarget(&props, &rt)) ||
      FAILED(rt->BindDC(dc, &bounds)) ||
      FAILED(rt->CreateSolidColorBrush(ColorF(0u), &ink)))
    return false;
  rt->BeginDraw();
  unsigned bg = dark ? 0x131922 : 0xf6f8fc, fg = dark ? 0xf3f6ff : 0x172338,
           dim = dark ? 0xb0bed1 : 0x52647a,
           active = dark ? 0x86e1ca : 0x006c60,
           tint = dark ? 0x193d3d : 0xdaf4ed, soft = dark ? 0x253043 : 0xe6ebf3;
  rt->Clear(ColorF(bg));
  auto block = [&](float x, float y, float a, float b, unsigned c,
                   float r = 7) {
    ink->SetColor(ColorF(c));
    rt->FillRoundedRectangle(RoundedRect(RectF(x, y, x + a, y + b), r, r),
                             ink.Get());
  };
  auto label = [&](std::wstring s, float x, float y, float a, float b,
                   float size, unsigned c, bool bold = false,
                   bool center = false, bool wrap = false) {
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(write->CreateTextFormat(
            L"Yu Gothic UI", nullptr,
            bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
            L"ja-JP", &fmt)))
      return;
    if (!wrap) {
      for (auto &ch : s)
        if (ch == 10 || ch == 13 || ch == 9)
          ch = ' ';
      fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
      fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
      DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
      ComPtr<IDWriteInlineObject> dots;
      write->CreateEllipsisTrimmingSign(fmt.Get(), &dots);
      fmt->SetTrimming(&trim, dots.Get());
    }
    if (center)
      fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    ink->SetColor(ColorF(c));
    rt->DrawText(s.c_str(), UINT(s.size()), fmt.Get(),
                 RectF(x, y, x + a, y + b), ink.Get(),
                 D2D1_DRAW_TEXT_OPTIONS_CLIP);
  };
  block(19, 17, 21, 21, active, 6);
  block(24, 22, 11, 3, bg, 1);
  block(24, 29, 7, 3, bg, 1);
  label(L"Clipvionyx", 49, 9, 126, 34, 21, fg, true);
  label(status, 182, 10, 205, 32, 13, dim, true);
  block(393, 12, 70, 30, hover == 5 ? tint : soft);
  label(lab ? L"テーマ" : L"監視切替", 393, 12, 70, 30, 13, fg, true, true);
  label(L"×", 468, 8, 44, 36, 22, hover == 6 ? active : dim, false, true);
  const wchar_t *tabs[] = {L"テキスト", L"画像", L"ファイル", L"定型文"};
  for (int i = 0; i < 4; ++i) {
    float x = i == 3 ? 407.f : 16.f + i * 104;
    if (tab == i || hover == i || i == 3)
      block(x, 54, 100, 33, tab == i ? tint : soft);
    label(tabs[i], x, 54, 100, 33, 15, tab == i ? active : dim, true, true);
    if (tab == i)
      block(x + 34, 85, 32, 2, active);
  }
  block(16, 99, 492, 35, soft);
  if (search && GetFocus() == search)
    block(25, 131, 474, 2, active);
  if (!search)
    label(L"検索    Ctrl + F", 30, 99, 460, 35, 14, dim);
  if (rows.empty())
    label(lab        ? L"表示する項目がありません"
          : tab == 3 ? L"テキスト履歴を右クリックして登録"
                     : L"コピーした履歴がここに表示されます",
          18, 210, 488, 100, 17, dim, true, true);
  else if (detail) {
    auto &row = rows[index];
    if (row.image) {
      if (!picture(rt.Get(), *row.image, RectF(20, 150, 504, 450)))
        label(L"画像を表示できません", 20, 160, 480, 50, 16, fg);
    } else
      label(row.title + L"\n\n" + row.note, 24, 154, 475, 300, 16, fg, false,
            false, true);
  } else
    for (int i = first; i < std::min(int(rows.size()), first + visible); ++i) {
      auto &row = rows[i];
      float y = 145.f + 36 * (i - first);
      bool sel = i == index;
      if (sel || hover == 10 + i)
        block(16, y, 492, 34, sel ? tint : soft);
      if (sel)
        block(16, y + 6, 3, 22, active, 2);
      block(26, y + 6, 24, 22, sel ? active : soft, 5);
      label(std::wstring(1, keys[i]), 26, y + 5, 24, 23, 13, sel ? bg : dim,
            true, true);
      if (row.image &&
          !picture(rt.Get(), *row.image, RectF(59, y + 3, 104, y + 31)))
        label(L"—", 61, y, 42, 34, 14, dim);
      float left = row.image ? 114.f : 61.f;
      label(row.title, left, y, 373 - left, 34, 15, fg, sel);
      label(row.note, 380, y, 118, 34, 12, dim);
      if (row.pinned)
        block(367, y + 14, 6, 6, active);
    }
  if (!detail && rows.size() > visible) {
    block(512, 146, 3, 322, soft, 1);
    block(512, 146 + 322.f * first / rows.size(), 3,
          322.f * visible / rows.size(), dim, 1);
  }
  block(16, 477, 492, 1, soft, 0);
  label(
      detail     ? L"Esc   一覧に戻る"
      : tab == 2 ? L"Enter   操作の詳細       Esc   閉じる"
      : lab
          ? L"Enter   詳細      ↑ ↓   選択      Tab   切替      Esc   終了"
          : L"Enter 貼付    Ctrl+C コピー    Space 詳細    右クリック メニュー",
      20, 480, 482, 28, 13, dim, true);
  return SUCCEEDED(rt->EndDraw());
}
void Panel::refresh() {
  if (hwnd)
    InvalidateRect(hwnd, nullptr, FALSE);
  if (search)
    InvalidateRect(search, nullptr, TRUE);
}
void Panel::select(int i) {
  index = std::clamp(i, 0, std::max(0, int(rows.size()) - 1));
  int oldFirst = first;
  first = std::clamp(first, std::max(0, index - visible + 1), index);
  if (viewport && oldFirst != first)
    viewport();
  refresh();
}
int Panel::hit(int x, int y) {
  if (y >= 54 && y < 87)
    for (int i = 0; i < 4; i++) {
      int l = i == 3 ? 407 : 16 + 104 * i;
      if (x >= l && x < l + 100)
        return i;
    }
  if (y >= 10 && y < 44 && x >= 393 && x < 512)
    return x < 465 ? 5 : 6;
  if (!detail && x >= 16 && x < 508 && y >= 145 && y < 469 &&
      first + (y - 145) / 36 < int(rows.size()))
    return 10 + first + (y - 145) / 36;
  return -1;
}
bool Panel::key(int k) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  if (k == VK_ESCAPE) {
    if (detail) {
      detail = false;
      refresh();
    } else
      hide();
  } else if (k == VK_TAB) {
    tab = (tab + (GetKeyState(VK_SHIFT) < 0 ? 3 : 1)) % 4;
    reload();
  } else if (ctrl && k == 'F')
    SetFocus(search);
  else if (k == VK_DOWN || k == VK_UP)
    select(index + (k == VK_UP ? -1 : 1));
  else if (!rows.empty()) {
    if (ctrl && k == 'C')
      activate(1);
    else if ((ctrl && k == 'P') || k == VK_F2)
      activate(2);
    else if (k == VK_DELETE)
      activate(3);
    else if (ctrl && k == 'N')
      activate(4);
    else if (k == VK_SPACE) {
      if (lab || detail) {
        detail = !detail;
        refresh();
      } else
        activate(5);
    } else if (k == VK_RETURN)
      activate(0);
    else if (!ctrl && k > 0 && k < 128) {
      auto p = wcschr(keys, wchar_t(k));
      if (p && p - keys < int(rows.size())) {
        select(int(p - keys));
        activate(0);
      }
    }
  } else
    return false;
  return true;
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto p = (Panel *)GetWindowLongPtr(h, GWLP_USERDATA);
  if (m == WM_NCCREATE) {
    p = (Panel *)((CREATESTRUCT *)l)->lpCreateParams;
    SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)p);
    p->hwnd = h;
  }
  if (!p)
    return DefWindowProc(h, m, w, l);
  switch (m) {
  case WM_PAINT: {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    if (!p->render(dc, r.right, r.bottom))
      TextOut(dc, 0, 0, L"Render failed", 13);
    EndPaint(h, &ps);
    return 0;
  }
  case WM_MOUSELEAVE:
    p->hover = -1;
    p->refresh();
    return 0;
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP: {
    if (m == WM_MOUSEMOVE) {
      TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
      TrackMouseEvent(&t);
    }
    int i = p->hit(MulDiv(GET_X_LPARAM(l), 96, p->dpi),
                   MulDiv(GET_Y_LPARAM(l), 96, p->dpi));
    if (p->hover != i) {
      p->hover = i;
      p->refresh();
    }
    if (m == WM_LBUTTONUP) {
      SetFocus(h);
      if (i >= 10) {
        p->select(i - 10);
        p->activate(0);
      } else if (i == 5)
        p->pause();
      else if (i == 6)
        p->hide();
      else if (i >= 0 && i <= 3) {
        p->tab = i;
        p->reload();
      }
    }
    return 0;
  }
  case WM_MOUSEWHEEL:
    p->select(p->index + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1));
    return 0;
  case WM_KEYDOWN:
    if (p->key((int)w))
      return 0;
    break;
  case WM_CTLCOLOREDIT:
    SetTextColor((HDC)w, p->dark ? RGB(243, 246, 255) : RGB(23, 35, 56));
    SetBkColor((HDC)w, p->dark ? RGB(37, 48, 67) : RGB(230, 235, 243));
    SetDCBrushColor((HDC)w, GetBkColor((HDC)w));
    return (LRESULT)GetStockObject(DC_BRUSH);
  case WM_COMMAND:
    if (HIWORD(w) == EN_SETFOCUS || HIWORD(w) == EN_KILLFOCUS)
      p->refresh();
    if (HIWORD(w) == EN_CHANGE)
      p->reload();
    return 0;
  case WM_CLOSE:
    p->hide();
    return 0;
  case WM_DPICHANGED:
    p->dpi = HIWORD(w);
    if (IsWindowVisible(h))
      p->show();
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
void Panel::create() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASS c{};
  c.lpfnWndProc = proc;
  c.hInstance = GetModuleHandle(nullptr);
  c.lpszClassName = L"ClipvionyxPanel";
  c.hIcon = LoadIcon(c.hInstance, MAKEINTRESOURCE(101));
  c.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClass(&c);
  CreateWindowEx(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, c.lpszClassName,
                 L"Clipvionyx", WS_POPUP | WS_CLIPCHILDREN, 0, 0, width, height,
                 nullptr, nullptr, c.hInstance, this);
  dpi = GetDpiForWindow(hwnd);
  search =
      CreateWindowEx(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0,
                     0, 1, 1, hwnd, nullptr, c.hInstance, nullptr);
  SendMessage(search, EM_SETLIMITTEXT, 256, 0);
  SendMessage(search, 0x1501, TRUE, (LPARAM)L"検索    Ctrl + F");
}
void Panel::show() {
  POINT pt{};
  GetCursorPos(&pt);
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfo(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
  auto r = mi.rcWork;
  auto px = [this](int n) { return MulDiv(n, dpi, 96); };
  int w = px(width), h = px(height);
  SetWindowPos(
      hwnd, HWND_TOPMOST, std::max(r.left, std::min(pt.x, r.right - w)),
      std::max(r.top, std::min(pt.y, r.bottom - h)), w, h, SWP_SHOWWINDOW);
  MoveWindow(search, px(29), px(106), px(463), px(22), TRUE);
  auto old = (HFONT)SendMessage(search, WM_GETFONT, 0, 0);
  auto font = CreateFont(-px(15), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         0, 0, L"Yu Gothic UI");
  SendMessage(search, WM_SETFONT, (WPARAM)font, TRUE);
  if (old)
    DeleteObject(old);
  SetForegroundWindow(hwnd);
  SetFocus(hwnd);
}
int Panel::run() {
  MSG msg{};
  while (GetMessage(&msg, nullptr, 0, 0) > 0) {
    if (msg.hwnd == search && msg.message == WM_KEYDOWN &&
        (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
      auto context = ImmGetContext(search);
      bool composing = context && ImmGetCompositionString(context, GCS_COMPSTR,
                                                          nullptr, 0) > 0;
      if (context)
        ImmReleaseContext(search, context);
      if (!composing) {
        SetFocus(hwnd);
        continue;
      }
    }
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  return int(msg.wParam);
}
} // namespace clipvionyx
