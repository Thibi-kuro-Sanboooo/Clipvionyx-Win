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
  if (im.format == Encoding::dib && im.bytes.size() >= 40 && im.width <= 1024 &&
      im.height <= 1024) {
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
  const auto colors = ui::Palette::theme(dark);
  const auto bg = colors.bg, fg = colors.fg, dim = colors.muted,
             active = colors.accent, tint = colors.tint, soft = colors.soft;
  const auto W = grid.width, H = grid.height, barY = grid.bar();
  rt->Clear(ColorF(bg));
  auto block = [&](float x, float y, float a, float b, unsigned c,
                   float r = 7) {
    ink->SetColor(ColorF(c));
    rt->FillRoundedRectangle(RoundedRect(RectF(x, y, x + a, y + b), r, r),
                             ink.Get());
  };
  struct Style {
    float size;
    bool bold, center, wrap;
    ComPtr<IDWriteTextFormat> font;
  };
  std::vector<Style> styles;
  auto label = [&](std::wstring s, float x, float y, float a, float b,
                   float size, unsigned c, bool bold = false,
                   bool center = false, bool wrap = false) {
    auto cached = std::find_if(styles.begin(), styles.end(), [&](const Style &f) {
      return size == f.size && bold == f.bold && center == f.center && wrap == f.wrap;
    });
    ComPtr<IDWriteTextFormat> fmt;
    if (cached != styles.end()) {
      fmt = cached->font;
    } else {
      if (FAILED(write->CreateTextFormat(
              L"Yu Gothic UI", nullptr,
              bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
              DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
              L"ja-JP", &fmt)))
        return;
      if (!wrap) {
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> dots;
        write->CreateEllipsisTrimmingSign(fmt.Get(), &dots);
        fmt->SetTrimming(&trim, dots.Get());
      }
      if (center)
        fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
      styles.push_back({size, bold, center, wrap, fmt});
    }
    if (!wrap)
      for (auto &ch : s)
        if (ch == 10 || ch == 13 || ch == 9)
          ch = ' ';
    ink->SetColor(ColorF(c));
    rt->DrawText(s.c_str(), UINT(s.size()), fmt.Get(),
                 RectF(x, y, x + a, y + b), ink.Get(),
                 D2D1_DRAW_TEXT_OPTIONS_CLIP);
  };
  // The only permanent controls above the list are monitoring and close.
  block(17, 14, 25, 25, active, 7);
  block(22, 19, 15, 3, bg, 1);
  block(22, 25, 11, 3, bg, 1);
  block(22, 31, 7, 2, bg, 1);
  label(L"Clipvionyx", 50, 9, 119, 34, 21, fg, true);
  const auto monitor = grid.monitor(), close = grid.close();
  const auto indicator = hasError ? colors.warn : !monitored ? colors.quiet :
                         ephemeral ? active : colors.good;
  block(167, 22, 8, 8, indicator, 4);
  label(status, 182, 10, monitor.x - 186, 32, 13, indicator, true);
  block(monitor.x, monitor.y, monitor.w, monitor.h,
        hover.area == Area::monitor ? tint : soft);
  label(lab ? L"テーマ" : monitored ? L"一時停止" : L"監視再開",
        monitor.x, monitor.y, monitor.w, monitor.h, 13, fg, true, true);
  label(L"×", close.x, close.y, close.w, close.h, 22,
        hover.area == Area::close ? active : dim, false, true);
  buttons.clear();
  auto button = [&](int x, int y, int w, int id, std::wstring title,
                    bool primary = false) {
    int order = int(buttons.size());
    buttons.push_back({x, y, w, id, title});
    bool hot = hover == Hit{Area::button, id} || focus == order;
    if (focus == order)
      block(x - 2, y - 2, w + 4, 35, active);
    block(x, y, w, 31, primary ? active : hot ? colors.hover : soft);
    label(title, x, y, w, 31, 14,
          primary   ? bg
          : id == 3 || id == 144 || id == 145 ? colors.warn
          : hot     ? active
                    : fg,
          true, true);
  };
  if (page) {
    label(heading, 20, 53, W - (page==1 || page==2 ? 324 : 162), 34, 19, fg, true);
    if (page == 1)
      button(W - 304,54,164,139,copyKeys ? L"キー：コピーのみ" : L"キー：貼り付け");
    if (page == 2)
      button(W - 304,54,164,140,L"複製して編集");
    button(W - 130, 54, 112, 90,
           !ocrOrigin.empty() ? L"OCR に戻る" :
           page == ui::Workspace::shortcut ? L"設定に戻る" :
           page == ui::Workspace::dropReport ? L"取り込みに戻る" :
           page == ui::Workspace::calendar ? L"絞り込みに戻る" :
           page == ui::Workspace::shelfEdit || page == ui::Workspace::shelfFilter ? L"画像定型に戻る" :
           page == ui::Workspace::consent ? L"OCR 設定へ" :
           page == ui::Workspace::canvas ? L"編集を破棄" :
           page == ui::Workspace::resize || page == ui::Workspace::jpeg ||
           page == 7 || editorMenu ? L"編集へ戻る" : L"一覧に戻る");
    if (page == ui::Workspace::canvas && canvasPreview) {
      const int ops[] = {0,2,3,4,5};
      const wchar_t *names[] = {L"切り抜き", L"モザイク", L"枠線", L"矢印", L"文字"};
      for (int j=0; j<5; ++j) {
        auto b = grid.action(j,5,0);
        button(b.x,96,b.w,120+ops[j],names[j],brush==ops[j]);
      }
      auto c = grid.canvas();
      block(c.x-6,c.y-7,c.w+12,c.h+14,colors.surface);
      auto v = projection();
      auto rect = RectF(float(v.left), float(v.top), float(v.left+v.w), float(v.top+v.h));
      if (!picture(rt.Get(), *canvasPreview, rect))
        label(L"プレビューを表示できません",c.x,c.y,c.w,32,14,colors.warn);
      auto selected = drag ? drag : selection;
      if (selected) {
        auto a = selected->area();
        auto convert = [&](int x, int y) {
          return Point2F(float(v.left+x*v.w/pixelsX), float(v.top+y*v.h/pixelsY));
        };
        auto p1=convert(a.x,a.y),p2=convert(a.x+a.w,a.y+a.h);
        for (int layer=0; layer<2; ++layer) {
          ink->SetColor(ColorF(layer ? active : bg));
          float s = layer ? 1.5f : 4.f;
          if (brush == 4) {
            auto end = convert(selected->end.x,selected->end.y);
            rt->DrawLine(convert(selected->start.x,selected->start.y),end,ink.Get(),s);
            rt->DrawEllipse(Ellipse(end,4,4),ink.Get(),s);
          } else {
            rt->DrawRectangle(RectF(p1.x,p1.y,p2.x,p2.y),ink.Get(),s);
          }
        }
      }
      const wchar_t *actions[] = {L"元に戻す", L"サイズ変更", L"画像コピー", L"別保存…",
                                  L"詳細で確認", L"数値で編集", L"静止PNG出力", L"静止JPEG品質…"};
      for (int j=0; j<8; ++j) {
        auto b=grid.action(j%4,4,j/4);
        button(b.x,b.y,b.w,130+j,actions[j],j==3);
      }
    } else if (page == ui::Workspace::resize || page == ui::Workspace::jpeg) {
      const bool size = page == ui::Workspace::resize;
      for (int i=0; i<(size ? 2 : 1); ++i) {
        auto b=grid.field(page,i);
        label(!size ? L"JPEG 品質  1 〜 100" : i ? L"高さ (px)" : L"幅 (px)",
              b.x,b.y-37,b.w,27,15,dim,true);
        block(b.x-7,b.y-7,b.w+14,38,soft);
      }
      label(size ? L"縦横を個別に指定  /  最大 3,200 万画素" :
                   L"透過なし  /  原画像とは別に Exports へ保存",
            20,198,W-40,36,14,dim);
      auto b=grid.action(0,2,0);
      button(b.x,b.y,b.w,91,size ? L"サイズを適用" : L"JPEG を保存",true);
    } else if (page == ui::Workspace::reading) {
      block(16, 107, grid.content(), 102, colors.surface);
      label(L"文字を認識中…", 34, 122, W - 68, 30, 18, active, true);
      label(L"Windows OCR を使用中です。戻ると結果を破棄します。",
            34, 157, W - 68, 30, 14, dim);
    } else if (page == ui::Workspace::shortcut) {
      label(L"組合せを半角で入力  /  例：Ctrl+Alt+V、Ctrl+Shift+F8",22,106,W-44,26,15,fg,true);
      auto b=grid.field(page,0);
      block(b.x-10,b.y-8,b.w+20,b.h+16,soft);
      if (GetFocus()==fields[0]) block(b.x,b.y+b.h+4,b.w,2,active);
      label(L"Ctrl・Alt・Shift のうち 2 つ以上と、A–Z・0–9・F1–F11",22,210,W-44,26,14,fg);
      label(L"他のアプリや入力言語の切替と重ならないキーを指定してください。",22,248,W-44,24,13,dim);
      label(L"登録に失敗したときは、以前のキーを維持します。",22,278,W-44,24,13,dim);
      b=grid.action(0,3,0); button(b.x,b.y,b.w,90,L"キャンセル");
      b=grid.action(1,3,0); button(b.x,b.y,b.w,92,L"初期値を入力");
      b=grid.action(2,3,0); button(b.x,b.y,b.w,91,L"登録して保存",true);
    } else if (page == ui::Workspace::shelfEdit || page == ui::Workspace::shelfFilter) {
      const bool editShelf=page==ui::Workspace::shelfEdit;
      for (int i=0;i<(editShelf ? 2 : 1);++i) {
        const auto b=grid.field(page,i);
        label(!editShelf ? L"名前・分類・ファイル名の一部" : i ? L"分類（任意）" : L"表示名（空欄ならファイル名）",
              b.x,b.y-34,b.w,28,14,dim,true);
        block(b.x-7,b.y-7,b.w+14,b.h+14,soft);
        if (GetFocus()==fields[i]) block(b.x,b.y+b.h+4,b.w,2,active);
      }
      label(editShelf ? L"登録画像や履歴の原本は変更しません。" : L"画像の認識文字はこの画面では検索しません。",
            24,editShelf ? 291 : 205,W-48,32,14,dim);
      const auto b=grid.action(0,2,0);
      button(b.x,b.y,b.w,91,editShelf ? L"表示名と分類を保存" : L"絞り込む",true);
      if (!editShelf) {
        const auto c=grid.action(1,2,0);
        button(c.x,c.y,c.w,92,L"絞り込みを解除");
      }
    } else if (page == ui::Workspace::calendar) {
      const auto m=visibleMonth; const int start=m.firstWeekday();
      const wchar_t *week=L"日月火水木金土";
      for (int i=0;i<7;++i) {
        const auto cell=grid.calendarDay(i);
        label(std::wstring(1,week[i]),cell.x,112,cell.w,26,14,dim,true,true);
      }
      for(int day=1;day<=m.count();++day) {
        const auto cell=grid.calendarDay(start+day-1);
        button(cell.x,cell.y,cell.w,150+day,std::to_wstring(day),calendarCounts && (*calendarCounts)[day]>0);
      }
      auto b=grid.action(0,3,0);button(b.x,b.y,b.w,92,L"前の月");
      b=grid.action(1,3,0);button(b.x,b.y,b.w,93,L"翌月");
      b=grid.action(2,3,0);button(b.x,b.y,b.w,94,L"日付を解除");
      b=grid.action(0,3,1);button(b.x,b.y,b.w,95,L"今日");
      b=grid.action(1,3,1);button(b.x,b.y,b.w,96,L"昨日");
      b=grid.action(2,3,1);button(b.x,b.y,b.w,97,L"直近7日");
    } else if (page == ui::Workspace::consent) {
      block(16,99,grid.content(),250,soft);
      label(L"新しい画像だけを端末内の Windows OCR で解析します。",30,116,W-60,26,15,fg,true);
      label(L"文字は履歴 DB とバックアップに平文で残ります。",30,159,W-60,26,15,colors.warn,true);
      label(L"停止後も登録済み・書き込み中の文字は残り得ます。",30,191,W-60,24,14,fg);
      label(L"機密情報を含むアプリは事前に監視から除外してください。",30,222,W-60,24,14,fg);
      label(L"一時履歴と除外アプリは対象外です。",30,274,W-60,23,13,dim);
      label(L"大きな画像や混雑時は自動登録を省略します。",30,299,W-60,23,13,dim);
      auto b=grid.action(0,2,0);
      button(b.x,b.y,b.w,90,L"キャンセル");
      b=grid.action(1,2,0);
      button(b.x,b.y,b.w,91,L"同意して有効化",true);
    } else if (page == ui::Workspace::retention) {
      label(L"0 は無制限  /  上限を超えた古い履歴は適用時に削除されます",
            18,92,W-36,25,13,colors.warn,true);
      constexpr const wchar_t *names[]={L"テキスト履歴  /  件", L"画像履歴  /  件",
             L"ファイルの操作記録  /  件", L"画像の総容量  /  バイト", L"保持期間  /  日"};
      for (int i=0;i<5;++i) {
        const auto b=grid.field(page,i);
        label(names[i],20,b.y-3,b.x-36,30,14,fg,true);
        block(b.x-9,b.y-5,b.w+18,b.h+10,soft);
        if (GetFocus()==fields[i]) block(b.x,b.y+b.h+3,b.w,2,active,1);
      }
      auto b=grid.action(0,2,0);
      button(b.x,b.y,b.w,90,L"キャンセル");
      b=grid.action(1,2,0);
      button(b.x,b.y,b.w,91,L"変更内容を確認",true);
    } else if (page == ui::Workspace::result) {
      for (int i : {2,3}) {
        auto b = grid.field(page, i);
        label(i == 2 ? L"原文  /  読み取り専用" : translationStatus,
              20, b.y - 31, W - 40, 23, 13, dim, true);
        block(16, b.y - 5, grid.content(), b.h + 10, soft);
        if (GetFocus() == fields[i])
          block(23, b.y + b.h + 3, W - 46, 2, active, 1);
      }
      const wchar_t *names[] = {L"原文をコピー", L"訳文をコピー", L"両方コピー",
                                L"原文を加工", L"原文を貼付", L"訳文を貼付"};
      for (int i = 0; i != 6; ++i) {
        auto b = grid.action(i%3, 3, i/3);
        button(b.x, b.y, b.w, 110+i, names[i], i == 0);
      }
    } else if (page == ui::Workspace::dropReport) {
      const auto b=grid.field(page,2);block(16,b.y-5,grid.content(),b.h+10,soft);
      label(L"読み取り専用 / 選択してコピーできます",16,barY,grid.content(),31,14,fg,true,true);
    } else if (page == ui::Workspace::comparison) {
      const auto b=grid.field(page,2);
      block(16,b.y-5,grid.content(),b.h+10,soft);
      label(L"− 上の履歴のみ    ＋ 下の履歴のみ    数字は元の行番号",16,barY,grid.content(),31,14,fg,true,true);
      label(L"読み取り専用  /  改行形式は区別しません。選択して Ctrl+C でコピー",
            16,barY+39,grid.content(),31,13,dim,true,true);
    } else if (page == 1 || page == 6) {
      for (int i = 0; i < int(options.size()); ++i) {
        auto box = grid.option(i);
        const bool danger = options[i].first.find(L"削除") != std::wstring::npos ||
                            options[i].first == L"上限を適用";
        const int order = int(buttons.size());
        buttons.push_back({box.x, box.y, box.w, 200 + i, options[i].first});
        const bool highlighted = hover == Hit{Area::button, 200 + i} || focus == order;
        if (focus == order)
          block(box.x - 2, box.y - 2, box.w + 4, box.h + 4, active);
        block(box.x, box.y, box.w, box.h, highlighted ? colors.hover : colors.surface);
        int y = box.y + (box.h - 43) / 2;
        label(options[i].first, box.x + 12, y, box.w - 28, 22, 14,
              danger ? colors.warn : highlighted ? active : fg, true);
        label(options[i].second, box.x + 12, y + 22, box.w - 24, 20, 13, dim);
      }
    } else {
      if (page == 2) {
        label(L"タイトル", 22, 96, 200, 24, 14, dim, true);
        label(L"グループ", W - 202, 96, 175, 24, 14, dim, true);
        block(16, 124, W - 230, 36, soft);
        block(W - 208, 124, 192, 36, soft);
      }
      int input = page == 2 ? 172 : 103;
      block(16, input, grid.content(), barY - input - 16, soft);
      const auto edit = [&](int pos, int id, const wchar_t *s) {
        auto box = grid.action(pos % 4, 4, pos / 4);
        button(box.x, box.y, box.w, id, s, id == 91);
      };
      edit(0, 91, page == 4 ? L"コピー" : page == 7 ? L"適用" :
                  page == 8 ? L"展開" : page == 9 ? L"変換" : L"保存");
      if (page == 2 || page == 3 || page == 4) {
        edit(1, 92, L"空白を除去");
        edit(2, 93, L"改行を除去");
        edit(3, 94, L"テンプレート");
        edit(4, 95, L"貼り付け");
        edit(5, 96, L"大文字");
        edit(6, 97, L"小文字");
      }
    }
  } else {
    const wchar_t *tabs[] = {L"テキスト", L"画像", L"ファイル", L"定型文"};
    block(16, 53, grid.tabWidth() * 3 - 4, 35, colors.surface, 8);
    for (int i = 0; i < 4; ++i) {
      const auto box = grid.tab(i);
      if (tab == i || hover == Hit{Area::tab, i} || i == 3)
        block(box.x, box.y, box.w, box.h, tab == i ? tint : soft);
      label(tabs[i], box.x, box.y, box.w, box.h, 15, tab == i ? active : dim, true, true);
      if (tab == i)
        block(box.x + box.w / 2 - 16, 85, 32, 2, active);
    }
    block(16, 99, W - 76, 35, soft);
    if (search && GetFocus() == search)
      block(25, 131, W - 94, 2, active);
    if (!search || (!GetWindowTextLength(search) && GetFocus() != search))
      label(L"検索    Ctrl + F", 30, 99, W - 174, 35, 14, dim);
    if (!rows.empty() || batch.active())
      label(batch.active() ? std::to_wstring(batch.total()) + L" 件選択" :
            std::to_wstring(index + 1) + L" / " + std::to_wstring(rows.size()),
            W - 134, 99, 72, 35, 13, dim, true, true);
    block(14, 142, W - 28, barY - 151, colors.surface);
    if (rows.empty()) {
      const bool query = search && GetWindowTextLength(search);
      label(loading ? L"読み込み中…" : query ? L"一致する履歴がありません"
                : tab == 3 ? L"「新規」から定型文を作成できます"
                : tab == 2 ? L"ファイルのコピー・切り取りをここに記録します"
                           : L"コピーした履歴がここに表示されます",
            18, 145, W - 36, barY - 154, 16, dim, true, true);
    } else if (detail) {
      auto &row = rows[index];
      if (row.image) {
        if (!picture(rt.Get(), *row.image, RectF(20, 150, W - 20, barY - 15),
                     zoom * 96 / dpi, offsetX, offsetY))
          label(L"画像を表示できません", 20, 160, W - 40, 50, 16, fg);
      } else
        label(row.title + L"\n\n" + row.note, 24, 154, W - 48, barY - 170, 16, fg, false,
              false, true);
    } else
      for (int i = first; i < std::min(int(rows.size()), first + lines());
           ++i) {
        auto &row = rows[i];
        const auto box = grid.row(i - first, step);
        float y = float(box.y);
        bool sel = i == index;
        const bool hot = hover == Hit{Area::row, i};
        if (sel || hot)
          block(box.x, y, box.w, box.h, sel ? tint : colors.hover);
        if (sel)
          block(box.x, y + 6, 3, box.h - 12, active, 2);
        float mid = y + box.h * .5f;
        if (batch.active()) {
          const bool checked = batch.has(row.id);
          block(28, mid - 10, 20, 20, checked ? active : dim, 5);
          if (checked)
            label(L"✓", 26, mid - 11, 24, 22, 15, bg, true, true);
          else
            block(30, mid - 8, 16, 16, sel ? tint : colors.surface, 3);
        } else {
          block(26, mid - 11, 24, 22, sel ? active : soft, 5);
          label(std::wstring(1, keys[i]), 26, mid - 11, 24, 22, 13,
                sel ? bg : dim, true, true);
        }
        if (row.image &&
            !picture(rt.Get(), *row.image, RectF(59, y + 2, 104, y + box.h - 2)))
          label(L"—", 61, y, 42, box.h, 14, dim);
        const float left = row.image ? 114.f : 61.f;
        const float meta = std::min(164, W / 4);
        const float tail = W - 26 - meta;
        label(row.title, left, y, tail - left - 20, box.h, fontSize, fg, sel);
        label(tab == 3 && !row.group.empty() ? row.group : row.note, tail, y,
              meta, box.h, 12, dim);
        if (row.pinned)
          block(tail - 13, mid - 3, 6, 6, active);
      }
    if (!detail && rows.size() > lines()) {
      const int track = barY - 155;
      block(W - 11, 146, 3, track, soft, 1);
      block(W - 11, 146 + float(track) * first / rows.size(), 3,
            float(track) * lines() / rows.size(), dim, 1);
    }

    const auto settings = grid.settings();
    button(settings.x, settings.y, settings.w, 50, L"設定");
    button(W - 53, 101, 37, 51, L"×");
    auto bar = [&](int tier,
            std::initializer_list<std::pair<int, const wchar_t *>> items) {
      int i = 0;
      for (auto [id, title] : items) {
        auto box = grid.action(i++, int(items.size()), tier);
        button(box.x, box.y, box.w, id, title, id == 1 || (id == 5 && tab == 2));
      }
    };
    if (batch.active()) {
      if (batch.confirm) {
        const auto caption = std::to_wstring(batch.ids.size()) + L" 件の履歴を削除";
        // A second click at the original delete prompt must not commit.
        bar(1, {{142,L"取り消す"},{145,caption.c_str()}});
        label(tab == 2 ? L"ファイル本体は削除されません" :
                         L"削除すると元に戻せません。対象を確認してください",
              16,barY,grid.content(),31,14,colors.warn,true,true);
      } else {
        if(tab==0 && !ephemeral)
          bar(0,{{171,L"前ページ"},{172,L"次ページ"},{141,L"頁内全選択"},{142,L"全解除"},{144,L"削除…"},{143,L"終了"}});
        else bar(0, {{141,L"すべて選択"},{142,L"全解除"},{144,L"選択を削除…"},{143,L"選択終了"}});
        if (tab == 0 && !ephemeral)
          bar(1, {{148,L"上→下コピー"},{149,L"下→上コピー"},{150,L"2件比較"},
                  {57,L"まとめて使う"},{147,L"順送り登録"}});
        else
          label(tab == 2 ? L"ファイル本体は変更しません。まとめ・順送りは通常のテキストのみ" :
                          L"まとめ・順送りは通常のテキスト履歴のみ対応しています",
                16,barY+37,grid.content(),31,13,dim,true,true);
      }
    } else if (detail && tab == 1) {
      bar(0, {{90, L"一覧に戻る"},
                {60, L"縮小"},
                {61, L"拡大"},
                {62, L"原寸"},
                {63, L"全体"}});
      bar(1, {{1, L"コピー"},
                {0, L"貼付"},
                {64, L"画像編集"},
                {65, L"OCR"},
                {66, L"保存先"}});
    } else if (detail) {
      bar(0, {{90, L"一覧に戻る"}, {3, L"削除"}});
    } else {
      if (tab == 2)
        bar(0,
            {{5, L"詳細"}, {2, L"ピン切替"}, {3, L"削除"}, {54, L"絞り込み"}});
      else if (tab == 3)
        bar(0, {{1, L"コピー"},
                  {0, L"貼付"},
                  {52, L"新規"},
                  {53, L"編集"},
                  {3, L"削除"}});
      else
        bar(0, {{1, L"コピー"},
                  {0, L"貼付"},
                  {5, L"詳細"},
                  {2, L"ピン切替"},
                  {3, L"削除"}});
      if (tab == 3)
        bar(1, {{55, L"並び替え"}, {190,L"グループ"}, {68, L"画像定型"}, {59, L"ツール"}});
      else if (tab == 0)
        bar(1, {{54, L"絞り込み"},
                  {56, L"複数選択"},
                  {57, L"まとめて"},
                  {58, L"順送り"}, {189,L"取り込み"},
                  {59, L"ツール"}});
      else
        bar(1, {{54, L"絞り込み"}, {56, L"複数選択"}, {66, L"保存先"}, {189,L"取り込み"}, {59, L"ツール"}});
    }
  }
  if (!notice.empty())
    label(notice, 16, H - 35, grid.content(), 30, 14,
          hasError ? colors.warn : active, true, true);
  else
    label(page == ui::Workspace::canvas ?
              (brush == 5 ? L"配置位置をクリックして文字を入力  /  Ctrl+Z で元に戻す" :
                            L"画像上をドラッグ  /  Ctrl+Z で元に戻す  /  数値指定も可能")
          : page ? L"F6  操作を選択     Enter  実行     Esc  戻る"
          : detail ? L"＋ / −  拡大・縮小     矢印  移動     Esc  戻る"
          : !batch.carried.empty() ? (L"ページ外 "+std::to_wstring(batch.carried.size())+L" 件を含む  /  連結コピー・2件比較のみ").c_str()
          : batch.active() ? L"クリック  切替     Shift  範囲     Ctrl+A  このページ     Esc  戻る"
          : !dateFilterLabel.empty() && tab!=3 ? dateFilterLabel.c_str() : tab == 2 ? L"クリック  操作の詳細     元ファイルは変更しません"
          : copyKeys ? L"クリック・Enter・1〜Z  コピー     Space  詳細     F6  操作"
          : L"クリック  コピー     Enter・1〜Z  貼付     Space  詳細     F6  操作",
          20, H - 35, W - 40, 30, 13, dim, true, true);
  return SUCCEEDED(rt->EndDraw());
}
void Panel::refresh() {
  if (hwnd)
    InvalidateRect(hwnd, nullptr, FALSE);
  if (search)
    InvalidateRect(search, nullptr, TRUE);
}
void Panel::cancelRange() {
  if (!rangeGesture) return;
  batch = std::move(rangeGesture->before);
  batch.confirm = false;
  rangeGesture.reset();
  press.reset();
  if (hwnd) {
    KillTimer(hwnd, 11);
    if (GetCapture() == hwnd) ReleaseCapture();
  }
  batchChanged();
}
void Panel::batchChanged() {
  ++revision;
  focus = -1;
  press.reset();
  buttons.clear();
  refresh();
}
void Panel::rangeTo(int next) {
  if (!rangeGesture || rows.empty()) return;
  auto &g = *rangeGesture;
  const int pos = std::clamp(next,0,int(rows.size())-1);
  if (g.moving && pos == index) return;
  g.moving = true;
  batch.enter(tab);
  if (!batch.range(visibleIds(),g.start(),rows[pos].id,g.base())) {
    cancelRange();
    return;
  }
  select(pos);
  batchChanged();
}
void Panel::select(int i) {
  const int next = std::clamp(i, 0, std::max(0, int(rows.size()) - 1));
  // A focused action must not silently transfer to a different history item,
  // even if a wheel/keyboard round trip returns to the same index.
  if (next != index) {
    ++revision;
    if (batch.confirm) { batch.confirm = false; buttons.clear(); }
    press.reset();
    focus = -1;
  }
  index = next;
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
    int extent = b.id >= 200 ? grid.option(b.id - 200).h : 31;
    if (ui::Box{b.x, b.y, b.w, extent}.contains(x, y))
      return {Area::button, b.id};
  }
  if (grid.monitor().contains(x, y))
    return {Area::monitor};
  if (grid.close().contains(x, y))
    return {Area::close};
  if (page)
    return {};
  for (int i = 0; i < 4; ++i)
    if (grid.tab(i).contains(x, y))
      return {Area::tab, i};
  if (!detail)
    for (int i = 0; i < lines() && i + first < int(rows.size()); ++i)
      if (grid.row(i, step).contains(x, y))
        return {Area::row, first + i};
  return {};
}
bool Panel::key(int k) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  if (rangeGesture) {
    if (k == VK_ESCAPE) cancelRange();
    return true;
  }
  if(!page&&!detail&&tab<3&&!batch.active()&&ctrl&&k=='D'&&GetKeyState(VK_SHIFT)>=0&&GetKeyState(VK_MENU)>=0){
    action(188);return true;
  }
  if (!page && !detail && tab < 3 && ctrl && k == 'A') {
    action(141);
    return true;
  }
  if (batch.active() && !page && !detail) {
    if (tab==0 && !ephemeral && ctrl && (k==VK_NEXT || k==VK_PRIOR)){action(k==VK_NEXT?172:171);return true;}
    if (k == VK_ESCAPE) { action(batch.confirm ? 142 : 143); return true; }
    if (k == VK_DELETE) { if (!batch.confirm) action(144); return true; }
    if (k == VK_SPACE || (k == VK_RETURN && focus < 0)) {
      if (!rows.empty() && !batch.confirm) { batch.toggle(selected()); batchChanged(); }
      return true;
    }
    if (k == VK_UP || k == VK_DOWN) {
      const auto from = batch.anchor ? batch.anchor : selected();
      select(index + (k == VK_UP ? -1 : 1));
      if (GetKeyState(VK_SHIFT) < 0 && !rows.empty()) {
        batch.range(visibleIds(),from,selected());
        batchChanged();
      }
      return true;
    }
    // 36-key paste, single-record Delete, context commands and queued paste
    // must never fall through from the checkbox view.
    if (k != VK_F6 && k != VK_RETURN && k != VK_TAB && k != VK_HOME &&
        k != VK_END && k != VK_PRIOR && k != VK_NEXT && !(ctrl && k == 'F') &&
        !(ctrl && k >= '1' && k <= '4')) return true;
    if (ctrl && k == VK_RETURN) return true;
  }
  if (ctrl && GetKeyState(VK_SHIFT) < 0 && k == VK_RETURN) {
    if (policy::queueShortcut(tab, page, detail, ephemeral))
      action(58);
    return true;
  }
  if (page == ui::Workspace::canvas && ctrl && k == 'Z') {
    action(130);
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
    if (k==VK_TAB && page==ui::Workspace::calendar) {return key(VK_F6);}
    if (k==VK_TAB && (page==ui::Workspace::shelfEdit || page==ui::Workspace::shelfFilter)) {
      SetFocus(fields[page==ui::Workspace::shelfEdit && GetKeyState(VK_SHIFT)<0 ? 1 : 0]);
      return true;
    }
    if (k==VK_TAB && page==ui::Workspace::shortcut) { SetFocus(fields[0]); return true; }
    if (k == VK_TAB && page == ui::Workspace::retention) {
      SetFocus(fields[GetKeyState(VK_SHIFT)<0 ? 4 : 0]);
      return true;
    }
    if (k == VK_TAB && (page == ui::Workspace::resize || page == ui::Workspace::jpeg)) {
      SetFocus(fields[GetKeyState(VK_SHIFT)<0 && page == ui::Workspace::resize ? 1 : 0]);
      return true;
    }
    if (k == VK_TAB && page != 1 && page != 6 && page != ui::Workspace::reading &&
        page != ui::Workspace::canvas && page != ui::Workspace::consent) {
      SetFocus(GetKeyState(VK_SHIFT)<0 ? fields[page == ui::Workspace::result ? 3 : 2]
                                         : fields[page == 2 ? 0 : 2]);
      return true;
    }
    return false;
  }
  if (!detail && ctrl && k >= '1' && k <= '4') {
    tab = k - '1';
    reload();
    return true;
  }
  if (!detail && !rows.empty() && (k == VK_HOME || k == VK_END ||
                                   k == VK_NEXT || k == VK_PRIOR)) {
    select(k == VK_HOME ? 0 : k == VK_END ? int(rows.size()) - 1
           : index + (k == VK_NEXT ? lines() : -lines()));
    return true;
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
    else if (k == VK_DELETE && !(detail && tab == 1))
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
      action(copyKeys && tab != 2 ? 1 : 0);
    else if (int item = policy::directKey(k, ctrl, detail, int(rows.size())); item >= 0) {
      select(item);
      action(copyKeys && tab != 2 ? 1 : 0);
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
    if (w == 11) {
      if (p->rangeGesture && p->rangeGesture->moving && GetCapture() == h) {
        const int step = p->rangeGesture->scroll;
        if (step) p->rangeTo(p->index + step);
      } else KillTimer(h,11);
      return 0;
    }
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
    if (y < MulDiv(45, p->dpi, 96) && x < MulDiv(p->grid.monitor().x, p->dpi, 96)) {
      ReleaseCapture();
      SendMessage(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
      return 0;
    }
    auto hit = p->hit(MulDiv(x, 96, p->dpi), MulDiv(y, 96, p->dpi));
    if (p->page == ui::Workspace::canvas && p->canvasPreview) {
      const auto v = p->projection();
      ui::Pt pos{MulDiv(x,96,p->dpi),MulDiv(y,96,p->dpi)};
      if (v.contains(pos)) {
        SetFocus(h);
        p->press.reset();
        p->selection.reset();
        p->drag = ui::Drag{v.pixel(pos),v.pixel(pos)};
        SetCapture(h);
        p->refresh();
        return 0;
      }
    }
    if (hit.area == Area::row && p->tab < 3) {
      SetFocus(h);
      p->rangeGesture = ui::RangeGesture{p->batch, p->rows[hit.index].id,
                                        bool(w & MK_CONTROL),bool(w & MK_SHIFT)};
      if (p->rangeGesture->shift && !p->rangeGesture->before.anchor)
        p->rangeGesture->before.anchor = p->selected();
    }
    p->press = p->intent(hit);
    p->pressed = {x, y};
    p->pan = !p->page && p->detail && p->tab == 1 && y >= MulDiv(145, p->dpi, 96) &&
             y < MulDiv(p->grid.bar() - 15, p->dpi, 96);
    if (p->pan || hit.area == Area::row) {
      SetCapture(h);
      if (GetCapture()!=h) {
        p->cancelRange();
        p->pan=false;
        p->press.reset();
      }
    }
    return 0;
  }
  case WM_CANCELMODE:
  case WM_CAPTURECHANGED:
    p->cancelRange();
    if (p->drag) {
      p->drag.reset();
      p->refresh();
    }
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
    if (p->page == ui::Workspace::canvas && p->drag) {
      const auto v = p->projection();
      p->drag->end = v.pixel({MulDiv(GET_X_LPARAM(l),96,p->dpi),
                              MulDiv(GET_Y_LPARAM(l),96,p->dpi)});
      if (m == WM_LBUTTONUP) {
        p->selection = std::exchange(p->drag,std::nullopt);
        ReleaseCapture();
        p->action(138);
      }
      p->refresh();
      return 0;
    }
    if (p->rangeGesture) {
      auto &g = *p->rangeGesture;
      const int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
      const auto motion = ui::motion(x-p->pressed.x,y-p->pressed.y,
                   std::max(3,MulDiv(6,p->dpi,96)),p->tab,g.before.active(),
                   g.additive || g.shift || (w & (MK_CONTROL|MK_SHIFT)));
      if (GetCapture()!=h || (m==WM_MOUSEMOVE && !(w & MK_LBUTTON)) ||
          (motion==ui::Motion::cancel && !g.moving)) {
        p->cancelRange();
        return 0;
      }
      if (g.moving || motion == ui::Motion::select) {
        const int rowY = MulDiv(y,96,p->dpi)-p->grid.row(0,p->step).y;
        const int slot = std::clamp(rowY/p->step,0,p->lines()-1);
        const int scroll = rowY < 0 ? -1 : rowY >= p->lines()*p->step ? 1 : 0;
        if (scroll != g.scroll) {
          g.scroll = scroll;
          if (scroll) SetTimer(h,11,90,nullptr); else KillTimer(h,11);
        }
        p->rangeTo(p->first + slot);
        if (m == WM_LBUTTONUP) {
          p->rangeGesture.reset();
          KillTimer(h,11);
          if (GetCapture() == h) ReleaseCapture();
        }
        return 0;
      }
      if (motion == ui::Motion::send) {
        const auto start = p->press;
        p->rangeGesture.reset();
        ReleaseCapture();
        if (m==WM_MOUSEMOVE && start && start->matches(p->intent(start->hit))) {
          p->select(start->hit.index);
          p->action(67);
        }
        return 0;
      }
      if (m==WM_LBUTTONUP) {
        const auto hit=p->hit(MulDiv(x,96,p->dpi),MulDiv(y,96,p->dpi));
        auto start=p->press;
        auto click=std::move(*p->rangeGesture);
        p->rangeGesture.reset();
        ReleaseCapture();
        if (!start || !start->matches(p->intent(hit)) || !IsWindowVisible(h)) return 0;
        const auto previous=p->selected();
        p->select(hit.index);
        if (click.before.active() || click.additive || click.shift ||
            (w & (MK_CONTROL|MK_SHIFT))) {
          p->batch.enter(p->tab);
          if (click.shift || (w & MK_SHIFT)) {
            p->batch.range(p->visibleIds(),click.before.anchor ? click.before.anchor : previous,
                           click.first, click.base());
          } else p->batch.toggle(click.first);
          p->batchChanged();
        } else p->action(p->tab == 2 ? 5 : 1);
        return 0;
      }
      return 0;
    }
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
    if (p->rangeGesture) return 0;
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
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLOREDIT:
    SetTextColor((HDC)w, p->dark ? RGB(241, 245, 252) : RGB(20, 34, 52));
    SetBkColor((HDC)w, p->dark ? RGB(27, 44, 67) : RGB(228, 235, 243));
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
  case WM_DISPLAYCHANGE: {
    if (!p->placing && IsWindowVisible(h) && p->search) {
      RECT r{};
      GetWindowRect(h, &r);
      if (m == WM_DPICHANGED && l)
        r = *reinterpret_cast<const RECT *>(l);
      p->position({r.left, r.top}, m == WM_DPICHANGED ? HIWORD(w) : GetDpiForWindow(h), false);
    }
    return 0;
  }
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
                 L"Clipvionyx", WS_POPUP | WS_CLIPCHILDREN, 0, 0, grid.width, grid.height,
                 nullptr, nullptr, c.hInstance, this);
  dpi = GetDpiForWindow(hwnd);
  search =
      CreateWindowEx(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0,
                     0, 1, 1, hwnd, nullptr, c.hInstance, nullptr);
  for (int i = 0; i < 5; ++i) {
    fields[i] = CreateWindowEx(
        0, L"EDIT", L"",
        WS_CHILD | WS_TABSTOP |
            (i == 2 || i == 3 ? ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL
                    : ES_AUTOHSCROLL),
        0, 0, 1, 1, hwnd, nullptr, c.hInstance, nullptr);
    SendMessage(fields[i], EM_SETLIMITTEXT, i >= 2 ? 16777216 : 300, 0);
  }
  SendMessage(search, EM_SETLIMITTEXT, 256, 0);
  SendMessage(search, 0x1501, TRUE, (LPARAM)L"検索    Ctrl + F");
}
void Panel::show() {
  POINT pt{};
  GetCursorPos(&pt);
  const auto requested = GetDpiForWindow(hwnd);
  position(pt, requested, true);
  // Moving the tool window to the cursor's screen can synchronously change
  // its DPI while SetWindowPos runs. Recompute once without reactivating it.
  const auto actual = GetDpiForWindow(hwnd);
  if (actual != requested)
    position(pt, actual, false);
  SetForegroundWindow(hwnd);
  SetFocus(hwnd);
}
void Panel::position(POINT pt, int requestedDpi, bool reveal) {
  if (placing)
    return;
  MONITORINFO mi{sizeof(mi)};
  if (!GetMonitorInfo(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi))
    return;
  placing = true;
  auto r = mi.rcWork;
  dpi = std::min({requestedDpi,
                  int((r.right - r.left) * 96 / 524),
                  int((r.bottom - r.top) * 96 / 484)});
  dpi = std::max(48, dpi);
  auto px = [this](int n) { return MulDiv(n, dpi, 96); };
  grid = ui::Layout::fit((r.right - r.left) * 96 / dpi,
                         (r.bottom - r.top) * 96 / dpi);
  invalidateTargets();
  int w = px(grid.width), h = px(grid.height);
  if (!rows.empty() && !page && !detail)
    select(index);
  SetWindowPos(
      hwnd, HWND_TOPMOST, std::max(r.left, std::min(pt.x, r.right - w)),
      std::max(r.top, std::min(pt.y, r.bottom - h)), w, h,
      reveal ? SWP_SHOWWINDOW : SWP_NOACTIVATE | SWP_NOZORDER);
  MoveWindow(search, px(29), px(106), px(grid.width - 164), px(22), TRUE);
  auto old = (HFONT)SendMessage(search, WM_GETFONT, 0, 0);
  auto font = CreateFont(-px(15), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         0, 0, L"Yu Gothic UI");
  SendMessage(search, WM_SETFONT, (WPARAM)font, TRUE);
  for (auto f : fields)
    SendMessage(f, WM_SETFONT, (WPARAM)font, TRUE);
  layout();
  if (old)
    DeleteObject(old);
  placing = false;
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
  for (int i = 0; i < 5; i++) {
    bool show = page == ui::Workspace::retention || (page == 2 && i < 3) || (i == 2 && page >= 3 && page <= 9 && page != 6)
                || (page == ui::Workspace::result && (i == 2 || i == 3))
                || ((page == ui::Workspace::comparison || page == ui::Workspace::dropReport) && i == 2)
                || (page == ui::Workspace::resize && i < 2)
                || (page == ui::Workspace::shelfEdit && i < 2)
                || ((page == ui::Workspace::jpeg || page == ui::Workspace::shortcut || page == ui::Workspace::shelfFilter) && i == 0);
    const auto box = grid.field(page, i);
    MoveWindow(fields[i], px(box.x), px(box.y), px(box.w), px(box.h), TRUE);
    ShowWindow(fields[i], show ? SW_SHOWNA : SW_HIDE);
  }
  refresh();
}
void Panel::form(int n, std::wstring title, std::wstring body,
                 std::wstring name, std::wstring group) {
  invalidateTargets();
  if (page == ui::Workspace::canvas && n != ui::Workspace::canvas) {
    canvasPreview.reset();
    selection.reset();
  }
  // Keep the translation edit, including its undo history, across a
  // nested edit of the OCR copy only. Leaving the form clears both.
  const bool keepDraft = !ocrOrigin.empty() &&
                        (n == 4 || n == 8 || n == ui::Workspace::result);
  if (!keepDraft || n == ui::Workspace::result)
    ocrOrigin.clear();
  editorMenu = false;
  if (n && n != ui::Workspace::comparison) batch = {};
  workspace.leave();
  page = n;
  KillTimer(hwnd, 9);
  notice.clear();
  heading = title;
  reset();
  buttons.clear();
  SetWindowText(fields[0], name.c_str());
  SetWindowText(fields[1], group.c_str());
  SendMessage(fields[2], EM_SETREADONLY, n == ui::Workspace::result || n == ui::Workspace::dropReport || n == ui::Workspace::comparison, 0);
  SetWindowText(fields[2], body.c_str());
  if (!keepDraft) {
    translationStatus.clear();
    SetWindowText(fields[3], L"");
  }
  SetWindowText(fields[4],L"");
  for (auto f : fields)
    if (f != fields[3] || !keepDraft)
      SendMessage(f, EM_EMPTYUNDOBUFFER, 0, 0);
  layout();
  SetFocus(n == ui::Workspace::shelfEdit || n == ui::Workspace::shelfFilter || n == ui::Workspace::shortcut || n == ui::Workspace::retention || n == 2 || n == ui::Workspace::resize || n == ui::Workspace::jpeg ? fields[0] :
           (n >= 3 && n <= 9 && n != 6) || n == ui::Workspace::result || n == ui::Workspace::dropReport || n == ui::Workspace::comparison ? fields[2] : hwnd);
}
void Panel::action(int id) {
  if (id>=148 && id<=150 && (page || detail || tab || ephemeral || batch.tab!=0 ||
                            batch.confirm || rangeGesture || loading)) return;
  if (!page && !detail && tab < 3) {
    if (id == 56 || id == 141) {
      batch.enter(tab);
      if (id == 141 && !loading) batch.all(visibleIds());
      batchChanged();
      return;
    }
    if (batch.active()) {
      switch (id) {
      case 142:
        if (batch.confirm) batch.confirm = false; else batch.clear();
        batchChanged();
        return;
      case 143:
        batch = {};
        batchChanged();
        return;
      case 144:
        if(!batch.carried.empty()){notify(L"別ページの選択があるため削除できません。全解除して選び直してください");return;}
        if (batch.ids.empty() || loading) { notify(L"削除する履歴を選択してください"); return; }
        for (const auto &r : rows)
          if (r.pinned && batch.has(r.id)) {
            notify(L"ピン留めした項目を選択から外してください");
            return;
          }
        batch.confirm = true;
        batchChanged();
        return;
      case 145:
        if (!batch.confirm) return;
        break;
      case 171: case 172: case 50: case 51: case 57: case 98: case 147: case 148: case 149: case 150: break;
      default: return;
      }
    }
  }
  if (!page && !detail && tab == 0 && id == 57 && !batch.active()) {
    if (ephemeral) { notify(L"一時履歴はまとめられません"); return; }
    action(56);
    notify(L"まとめたいテキストを選んでください");
    return;
  }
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
      z = std::min(float(grid.width - 40) / im->width, float(grid.bar() - 165) / im->height) * dpi / 96.f;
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
        if ((page == ui::Workspace::retention || page == ui::Workspace::shortcut || page == ui::Workspace::shelfEdit || page == ui::Workspace::shelfFilter) && msg.wParam==VK_RETURN) {
          if (!(msg.lParam & (1L<<30))) action(91);
          continue;
        }
        if (msg.wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) {
          if (GetKeyState(VK_SHIFT) >= 0 && !(msg.lParam & (1L << 30)))
            action(page == ui::Workspace::result ? (msg.hwnd == fields[3] ? 111 : 110) : 91);
          continue;
        }
        if (msg.wParam == VK_TAB) {
          const int first = (page == ui::Workspace::result || page == ui::Workspace::comparison || (page != 2 && page < 10)) ? 2 : 0;
          const int last = page == ui::Workspace::retention ? 4 : page == ui::Workspace::result ? 3 :
                           (page == ui::Workspace::jpeg || page == ui::Workspace::shortcut || page == ui::Workspace::shelfFilter) ? 0 :
                           (page == ui::Workspace::resize || page == ui::Workspace::shelfEdit) ? 1 : 2;
          const int direction = GetKeyState(VK_SHIFT)<0 ? -1 : 1;
          for (int i = first; i <= last; ++i) {
            if (msg.hwnd != fields[i]) continue;
            const int j = i + direction;
            SetFocus(j < first || j > last ? hwnd : fields[j]);
            break;
          }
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
