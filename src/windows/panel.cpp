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
using clipvionyx::policy::Area;
using clipvionyx::policy::Hit;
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
static bool picture(ID2D1RenderTarget *rt, const Image &im, D2D1_RECT_F box,
                    float zoom = 0, float dx = 0, float dy = 0) {
  if (im.bytes.empty() || im.bytes.size() > 128u * 1024 * 1024)
    return false;
  if (im.format == Encoding::dib && im.bytes.size() >= 40 && im.width <= 176 &&
      im.height <= 176) {
    BITMAPINFOHEADER head;
    memcpy(&head, im.bytes.data(), 40);
    if (head.biSize == 40 && head.biHeight == -int(im.height) &&
        head.biBitCount == 32 &&
        im.bytes.size() == 40 + im.width * im.height * 4) {
      ComPtr<ID2D1Bitmap> mini;
      auto props = BitmapProperties(
          PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
      if (SUCCEEDED(rt->CreateBitmap(SizeU(im.width, im.height),
                                     im.bytes.data() + 40, im.width * 4, props,
                                     &mini))) {
        float k = zoom > 0 ? zoom
                           : std::min((box.right - box.left) / im.width,
                                      (box.bottom - box.top) / im.height);
        float x = (box.left + box.right - im.width * k) / 2 + dx,
              y = (box.top + box.bottom - im.height * k) / 2 + dy;
        rt->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_ALIASED);
        rt->DrawBitmap(mini.Get(),
                       RectF(x, y, x + im.width * k, y + im.height * k));
        rt->PopAxisAlignedClip();
        return true;
      }
    }
  }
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
  if (zoom > 0)
    k = zoom;
  float x = (box.left + box.right - w * k) / 2,
        y = (box.top + box.bottom - h * k) / 2;
  x += dx;
  y += dy;
  auto resolution = std::min(k, 1.f);
  if (FAILED(f->CreateBitmapScaler(&scale)) ||
      FAILED(scale->Initialize(frame.Get(), std::max(1u, UINT(w * resolution)),
                               std::max(1u, UINT(h * resolution)),
                               WICBitmapInterpolationModeLinear)) ||
      FAILED(f->CreateFormatConverter(&cv)) ||
      FAILED(cv->Initialize(scale.Get(), GUID_WICPixelFormat32bppPBGRA,
                            WICBitmapDitherTypeNone, nullptr, 0,
                            WICBitmapPaletteTypeCustom)) ||
      FAILED(rt->CreateBitmapFromWicBitmap(cv.Get(), &bmp)))
    return false;
  rt->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_ALIASED);
  rt->DrawBitmap(bmp.Get(), RectF(x, y, x + w * k, y + h * k));
  rt->PopAxisAlignedClip();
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
  block(393, 12, 70, 30, hover.area == Area::monitor ? tint : soft);
  label(lab ? L"テーマ" : L"監視切替", 393, 12, 70, 30, 13, fg, true, true);
  label(L"×", 468, 8, 44, 36, 22, hover.area == Area::close ? active : dim, false, true);
  buttons.clear();
  auto button = [&](int x, int y, int w, int id, std::wstring title,
                    bool primary = false) {
    int order = int(buttons.size());
    buttons.push_back({x, y, w, id, title});
    bool hot = hover == Hit{Area::button, id} || focus == order;
    if (focus == order)
      block(x - 2, y - 2, w + 4, 35, active);
    block(x, y, w, 31, primary ? active : hot ? tint : soft);
    label(title, x, y, w, 31, 14,
          primary   ? bg
          : id == 3 ? (dark ? 0xffadaa : 0xa23240)
          : hot     ? active
                    : fg,
          true, true);
  };
  if (page) {
    label(heading, 20, 53, 360, 34, 19, fg, true);
    button(394, 54, 112, 90, L"一覧に戻る");
    if (page == 1 || page == 6) {
      for (int i = 0; i < int(options.size()); i++) {
        int y = 101 + (i / 2) * 64, x = 16 + (i % 2) * 250;
        button(x, y, 241, 200 + i, options[i].first);
        label(options[i].second, x + 6, y + 32, 232, 25, 13, dim);
      }
    } else {
      if (page == 2) {
        label(L"タイトル", 22, 96, 200, 24, 14, dim, true);
        label(L"グループ", 322, 96, 175, 24, 14, dim, true);
        block(16, 124, 294, 36, soft);
        block(316, 124, 192, 36, soft);
      }
      block(16, page == 2 ? 172 : 103, 492, page == 2 ? 286 : 355, soft);
      button(16, 474, 112, 91, page == 4 ? L"コピー" : L"保存", true);
      if (page == 2 || page == 3 || page == 4) {
        button(136, 474, 110, 92, L"空白を除去");
        button(254, 474, 110, 93, L"改行を除去");
        button(372, 474, 136, 94, L"テンプレート");
        button(16, 514, 112, 95, L"貼り付け");
        button(136, 514, 110, 96, L"大文字");
        button(254, 514, 110, 97, L"小文字");
      }
    }
  } else {
    const wchar_t *tabs[] = {L"テキスト", L"画像", L"ファイル", L"定型文"};
    for (int i = 0; i < 4; ++i) {
      float x = i == 3 ? 407.f : 16.f + i * 104;
      if (tab == i || hover == Hit{Area::tab, i} || i == 3)
        block(x, 54, 100, 33, tab == i ? tint : soft);
      label(tabs[i], x, 54, 100, 33, 15, tab == i ? active : dim, true, true);
      if (tab == i)
        block(x + 34, 85, 32, 2, active);
    }
    block(16, 99, 448, 35, soft);
    if (search && GetFocus() == search)
      block(25, 131, 426, 2, active);
    if (!search || (!GetWindowTextLength(search) && GetFocus() != search))
      label(L"検索    Ctrl + F", 30, 99, 416, 35, 14, dim);
    if (rows.empty())
      label(lab        ? L"表示する項目がありません"
            : tab == 3 ? L"テキスト履歴を右クリックして登録"
                       : L"コピーした履歴がここに表示されます",
            18, 210, 488, 100, 17, dim, true, true);
    else if (detail) {
      auto &row = rows[index];
      if (row.image) {
        if (!picture(rt.Get(), *row.image, RectF(20, 150, 504, 450),
                     zoom * 96 / dpi, offsetX, offsetY))
          label(L"画像を表示できません", 20, 160, 480, 50, 16, fg);
      } else
        label(row.title + L"\n\n" + row.note, 24, 154, 475, 300, 16, fg, false,
              false, true);
    } else
      for (int i = first; i < std::min(int(rows.size()), first + lines());
           ++i) {
        auto &row = rows[i];
        float y = 145.f + step * (i - first);
        bool sel = i == index;
        if (sel || hover == Hit{Area::row, i})
          block(16, y, 492, step - 2, sel ? tint : soft);
        if (sel)
          block(16, y + 6, 3, 22, active, 2);
        block(26, y + 6, 24, 22, sel ? active : soft, 5);
        label(std::wstring(1, keys[i]), 26, y + 5, 24, 23, 13, sel ? bg : dim,
              true, true);
        if (row.image &&
            !picture(rt.Get(), *row.image, RectF(59, y + 3, 104, y + 31)))
          label(L"—", 61, y, 42, 34, 14, dim);
        float left = row.image ? 114.f : 61.f;
        label(row.title, left, y, 373 - left, step - 2, fontSize, fg, sel);
        label(tab == 3 && !row.group.empty() ? row.group : row.note, 380, y,
              118, 34, 12, dim);
        if (row.marked)
          block(26, y + 30, 24, 3, active);
        if (row.pinned)
          block(367, y + 14, 6, 6, active);
      }
    if (!detail && rows.size() > lines()) {
      block(512, 146, 3, 322, soft, 1);
      block(512, 146 + 322.f * first / rows.size(), 3,
            322.f * lines() / rows.size(), dim, 1);
    }

    button(332, 54, 66, 50, L"設定");
    button(471, 101, 37, 51, L"×");
    auto bar =
        [&](int y,
            std::initializer_list<std::pair<int, const wchar_t *>> items) {
          int w = 498 / int(items.size()), x = 16;
          for (auto [id, t] : items) {
            button(x, y, w - 6, id, t, id == 1);
            x += w;
          }
        };
    if (detail && tab == 1) {
      bar(475, {{90, L"一覧に戻る"},
                {60, L"縮小"},
                {61, L"拡大"},
                {62, L"原寸"},
                {63, L"全体"}});
      bar(514, {{1, L"コピー"},
                {0, L"貼付"},
                {64, L"画像編集"},
                {65, L"OCR"},
                {66, L"保存先"}});
    } else if (detail) {
      bar(475, {{90, L"一覧に戻る"}, {3, L"削除"}});
    } else {
      if (tab == 2)
        bar(475,
            {{5, L"詳細"}, {2, L"ピン切替"}, {3, L"削除"}, {54, L"絞り込み"}});
      else if (tab == 3)
        bar(475, {{1, L"コピー"},
                  {0, L"貼付"},
                  {52, L"新規"},
                  {53, L"編集"},
                  {3, L"削除"}});
      else
        bar(475, {{1, L"コピー"},
                  {0, L"貼付"},
                  {5, L"詳細"},
                  {2, L"ピン切替"},
                  {3, L"削除"}});
      if (tab == 3)
        bar(514, {{55, L"並び替え"}, {68, L"画像定型"}, {59, L"ツール"}});
      else if (tab == 0)
        bar(514, {{54, L"絞り込み"},
                  {56, L"選択 ±"},
                  {57, L"まとめて"},
                  {58, L"順送り"},
                  {59, L"ツール"}});
      else
        bar(514, {{54, L"絞り込み"}, {66, L"保存先"}, {59, L"ツール"}});
    }
  }
  if (!notice.empty())
    label(notice, 16, 549, 492, 30, 14, active, true, true);
  else
    label(
        page ? L"F6  操作を選択     Enter  実行     Esc  戻る"
             : L"クリック  コピー     Enter  貼付     Space  詳細     F6  操作",
        20, 549, 484, 30, 13, dim, true, true);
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
  if (remember && !rows.empty())
    remember();
  int oldFirst = first;
  first = std::clamp(first, std::max(0, index - lines() + 1), index);
  if (viewport && oldFirst != first)
    viewport();
  refresh();
}
Hit Panel::hit(int x, int y) const {
  for (int i = 0; i < int(buttons.size()); ++i) {
    auto &b = buttons[i];
    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + 31)
      return {Area::button, b.id};
  }
  if (page && y >= 54)
    return {};
  if (y >= 54 && y < 87)
    for (int i = 0; i < 4; i++) {
      int l = i == 3 ? 407 : 16 + 104 * i;
      if (x >= l && x < l + 100)
        return {Area::tab, i};
    }
  if (y >= 10 && y < 44 && x >= 393 && x < 512)
    return {x < 465 ? Area::monitor : Area::close};
  if (!detail && x >= 16 && x < 508 && y >= 145 && y < 145 + lines() * step &&
      first + (y - 145) / step < int(rows.size()))
    return {Area::row, first + (y - 145) / step};
  return {};
}
bool Panel::key(int k) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  if (ctrl && GetKeyState(VK_SHIFT) < 0 && k == VK_RETURN) {
    action(58);
    return true;
  }
  if (k == VK_F6 && !buttons.empty()) {
    focus = (focus + 1) % buttons.size();
    refresh();
    return true;
  }
  if (k == VK_RETURN && focus >= 0 && focus < int(buttons.size())) {
    auto id = buttons[focus].id;
    focus = -1;
    action(id);
    return true;
  }
  if (k == VK_ESCAPE && (page || detail)) {
    action(90);
    return true;
  }
  if (page) {
    if (k == VK_TAB && page != 1 && page != 6) {
      SetFocus(page == 2 ? fields[0] : fields[2]);
      return true;
    }
    return false;
  }
  if (ctrl && k == VK_OEM_COMMA) {
    action(50);
    return true;
  }
  if (ctrl && k == 'N' && tab == 3) {
    action(52);
    return true;
  }
  if (ctrl && k == 'E') {
    action(53);
    return true;
  }
  if (detail && tab == 1) {
    if (k == VK_ADD || k == VK_OEM_PLUS) {
      action(61);
      return true;
    }
    if (k == VK_SUBTRACT || k == VK_OEM_MINUS) {
      action(60);
      return true;
    }
    if (k >= VK_LEFT && k <= VK_DOWN) {
      offsetX += k == VK_LEFT ? 40 : k == VK_RIGHT ? -40 : 0;
      offsetY += k == VK_UP ? 40 : k == VK_DOWN ? -40 : 0;
      refresh();
      return true;
    }
  }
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
      action(1);
    else if ((ctrl && k == 'P') || k == VK_F2)
      action(2);
    else if (k == VK_DELETE)
      action(3);
    else if (ctrl && k == 'N')
      action(4);
    else if (k == VK_SPACE) {
      if (detail && !lab)
        action(90);
      else if (lab) {
        detail = !detail;
        refresh();
      } else
        action(5);
    } else if (k == VK_RETURN)
      action(0);
    else if (int item = policy::directKey(k, ctrl, detail, int(rows.size())); item >= 0) {
      select(item);
      action(0);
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
  case WM_TIMER:
    if (w == 9) {
      KillTimer(h, 9);
      p->notice.clear();
      p->refresh();
      return 0;
    }
    break;
  case WM_PRINTCLIENT: {
    RECT r{};
    GetClientRect(h, &r);
    p->render((HDC)w, r.right, r.bottom);
    return 0;
  }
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
  case WM_LBUTTONDOWN: {
    auto x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
    if (y < MulDiv(45, p->dpi, 96) && x < MulDiv(380, p->dpi, 96)) {
      ReleaseCapture();
      SendMessage(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
      return 0;
    }
    auto hit = p->hit(MulDiv(x, 96, p->dpi), MulDiv(y, 96, p->dpi));
    p->press = p->intent(hit);
    p->pressed = {x, y};
    p->pan = p->detail && p->tab == 1 && y >= MulDiv(145, p->dpi, 96) &&
             y < MulDiv(460, p->dpi, 96);
    if (p->pan || hit.area == Area::row)
      SetCapture(h);
    return 0;
  }
  case WM_CANCELMODE:
  case WM_CAPTURECHANGED:
    p->press.reset();
    p->pan = false;
    break;
  case WM_MOUSELEAVE:
    if (GetCapture() != h)
      p->press.reset();
    p->hover = {};
    p->refresh();
    return 0;
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP: {
    if (m == WM_MOUSEMOVE && (w & MK_LBUTTON)) {
      int dx = GET_X_LPARAM(l) - p->pressed.x,
          dy = GET_Y_LPARAM(l) - p->pressed.y;
      if (p->pan) {
        p->offsetX += dx * 96.f / p->dpi;
        p->offsetY += dy * 96.f / p->dpi;
        p->pressed = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        p->refresh();
        return 0;
      }
      if (p->press && p->press->hit.area == Area::row &&
          (abs(dx) > 6 || abs(dy) > 6) && p->tab != 2) {
        auto drag = *p->press;
        p->press.reset();
        ReleaseCapture();
        if (drag.matches(p->intent(drag.hit))) {
          p->select(drag.hit.index);
          p->action(67);
        }
        return 0;
      }
    }
    if (m == WM_MOUSEMOVE) {
      TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
      TrackMouseEvent(&t);
    }
    auto i = p->hit(MulDiv(GET_X_LPARAM(l), 96, p->dpi),
                   MulDiv(GET_Y_LPARAM(l), 96, p->dpi));
    if (p->hover != i) {
      p->hover = i;
      p->refresh();
    }
    if (m == WM_LBUTTONUP) {
      auto start = std::exchange(p->press, std::nullopt);
      if (p->pan) {
        p->pan = false;
        ReleaseCapture();
        return 0;
      }
      if (GetCapture() == h)
        ReleaseCapture();
      if (!start || !start->matches(p->intent(i)))
        return 0;
      SetFocus(h);
      p->focus = -1;
      if (i.area == Area::button) {
        p->action(i.index);
      } else if (i.area == Area::row) {
        p->select(i.index);
        p->action(GetKeyState(VK_CONTROL) < 0 ? 56 : p->tab == 2 ? 5 : 1);
      } else if (i.area == Area::monitor)
        p->pause();
      else if (i.area == Area::close)
        p->hide();
      else if (i.area == Area::tab) {
        p->tab = i.index;
        p->reload();
      }
    }
    return 0;
  }
  case WM_MOUSEWHEEL:
    if (!p->page && p->detail && p->tab == 1) {
      p->action(GET_WHEEL_DELTA_WPARAM(w) > 0 ? 61 : 60);
      return 0;
    }
    if (p->page)
      return 0;
    p->select(p->index + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1));
    return 0;
  case WM_KEYDOWN:
    // Never repeat a destructive command or paste by holding down a key.
    if ((l & (1L << 30)) && w != VK_UP && w != VK_DOWN &&
        w != VK_LEFT && w != VK_RIGHT)
      return 0;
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
    if (HIWORD(w) == EN_CHANGE && (HWND)l == p->search && !p->muting)
      p->action(98);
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
  for (int i = 0; i < 3; ++i) {
    fields[i] = CreateWindowEx(
        0, L"EDIT", L"",
        WS_CHILD | WS_TABSTOP |
            (i == 2 ? ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL
                    : ES_AUTOHSCROLL),
        0, 0, 1, 1, hwnd, nullptr, c.hInstance, nullptr);
    SendMessage(fields[i], EM_SETLIMITTEXT, i == 2 ? 16777216 : 300, 0);
  }
  SendMessage(search, EM_SETLIMITTEXT, 256, 0);
  SendMessage(search, 0x1501, TRUE, (LPARAM)L"検索    Ctrl + F");
}
void Panel::show() {
  POINT pt{};
  GetCursorPos(&pt);
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfo(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
  auto r = mi.rcWork;
  dpi = std::min({int(GetDpiForWindow(hwnd)),
                  int((r.right - r.left) * 96 / width),
                  int((r.bottom - r.top) * 96 / height)});
  dpi = std::max(48, dpi);
  auto px = [this](int n) { return MulDiv(n, dpi, 96); };
  int w = px(width), h = px(height);
  SetWindowPos(
      hwnd, HWND_TOPMOST, std::max(r.left, std::min(pt.x, r.right - w)),
      std::max(r.top, std::min(pt.y, r.bottom - h)), w, h, SWP_SHOWWINDOW);
  MoveWindow(search, px(29), px(106), px(423), px(22), TRUE);
  auto old = (HFONT)SendMessage(search, WM_GETFONT, 0, 0);
  auto font = CreateFont(-px(15), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         0, 0, L"Yu Gothic UI");
  SendMessage(search, WM_SETFONT, (WPARAM)font, TRUE);
  for (auto f : fields)
    SendMessage(f, WM_SETFONT, (WPARAM)font, TRUE);
  layout();
  if (old)
    DeleteObject(old);
  SetForegroundWindow(hwnd);
  SetFocus(hwnd);
}
void Panel::notify(std::wstring text) {
  if (!notices)
    return;
  notice = std::move(text);
  if (hwnd)
    SetTimer(hwnd, 9, 3000, nullptr);
  refresh();
}
std::wstring Panel::field(int i) {
  std::wstring s(GetWindowTextLength(fields[i]) + 1, 0);
  s.resize(GetWindowText(fields[i], s.data(), int(s.size())));
  return s;
}
void Panel::layout() {
  if (!hwnd)
    return;
  auto px = [this](int n) { return MulDiv(n, dpi, 96); };
  ShowWindow(search, page ? SW_HIDE : SW_SHOWNA);
  for (int i = 0; i < 3; i++) {
    bool show = page == 2 || (i == 2 && page >= 3 && page != 6);
    int x = i == 1 ? 324 : 24, y = i < 2 ? 130 : page == 2 ? 180 : 111;
    MoveWindow(fields[i], px(x), px(y),
               px(i == 0   ? 278
                  : i == 1 ? 175
                           : 475),
               px(i < 2       ? 26
                  : page == 2 ? 270
                              : 339),
               TRUE);
    ShowWindow(fields[i], show ? SW_SHOWNA : SW_HIDE);
  }
  refresh();
}
void Panel::form(int n, std::wstring title, std::wstring body,
                 std::wstring name, std::wstring group) {
  invalidateTargets();
  page = n;
  heading = title;
  reset();
  buttons.clear();
  SetWindowText(fields[0], name.c_str());
  SetWindowText(fields[1], group.c_str());
  SetWindowText(fields[2], body.c_str());
  layout();
  SetFocus(n == 2 ? fields[0] : n >= 3 && n != 6 ? fields[2] : hwnd);
}
void Panel::action(int id) {
  if (id == 51) {
    muting = true;
    SetWindowText(search, L"");
    muting = false;
    SetFocus(hwnd);
    action(98);
    return;
  }
  if (id >= 60 && id <= 63) {
    float z = zoom ? zoom : 1;
    if (!zoom && !rows.empty() && rows[index].image) {
      auto im = rows[index].image;
      z = std::min(484.f / im->width, 300.f / im->height) * dpi / 96.f;
    }
    zoom = id == 60   ? std::max(.05f, z / 1.35f)
           : id == 61 ? std::min(12.f, z * 1.35f)
           : id == 62 ? 1.f
                      : 0.f;
    offsetX = offsetY = 0;
    refresh();
    return;
  }
  if (command)
    command(id);
  else if (id == 90) {
    detail = false;
    refresh();
  } else if (id == 98)
    reload();
  else if (id <= 5)
    activate(id);
}
int Panel::run() {
  MSG msg{};
  while (GetMessage(&msg, nullptr, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN && msg.hwnd != hwnd) {
      auto context = ImmGetContext(msg.hwnd);
      bool composing = context && ImmGetCompositionString(context, GCS_COMPSTR,
                                                          nullptr, 0) > 0;
      if (context)
        ImmReleaseContext(msg.hwnd, context);
      if (composing) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        continue;
      }
      if (msg.wParam == VK_F6) {
        SetFocus(hwnd);
        key(VK_F6);
        continue;
      }
      if (page) {
        if (msg.wParam == VK_ESCAPE) {
          action(90);
          continue;
        }
        if (msg.wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) {
          action(91);
          continue;
        }
        if (msg.wParam == VK_TAB) {
          SetFocus(page == 2 ? fields[msg.hwnd == fields[0]   ? 1
                                      : msg.hwnd == fields[1] ? 2
                                                              : 0]
                             : hwnd);
          continue;
        }
      }
    }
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
