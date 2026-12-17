#include "clipboard.hpp"
#include <cstdio>
#include <objbase.h>
using namespace clipvionyx;
static Image sample() {
  Image im{Encoding::dib, 96, 64, {}};
  BITMAPINFOHEADER h{40, 96, 64, 1, 32};
  im.bytes.resize(40 + 96 * 64 * 4);
  memcpy(im.bytes.data(), &h, 40);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 96; x++) {
      DWORD pixel = (x - 68) * (x - 68) + (y - 43) * (y - 43) < 85 ? 0xffdd84
                    : y < 32 - abs(x - 30) / 2                     ? 0x176856
                    : y < 36 - abs(x - 72) / 2                     ? 0x58ae94
                                                                   : 0x92cfea;
      memcpy(im.bytes.data() + 40 + (y * 96 + x) * 4, &pixel, 4);
    }
  return im;
}
static bool draw(Panel &p, int dpi, const wchar_t *prefix=L"panel-") {
  p.dpi = dpi;
  int w = MulDiv(p.grid.width, dpi, 96), h = MulDiv(p.grid.height, dpi, 96);
  HDC dc = CreateCompatibleDC(nullptr);
  BITMAPINFO bi{};
  bi.bmiHeader = {40, w, -h, 1, 32};
  void *pixels = nullptr;
  auto b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
  auto old = SelectObject(dc, b);
  bool ok = b && p.render(dc, w, h);
  GdiFlush();
  if (ok) {
    BITMAPFILEHEADER header{0x4d42, DWORD(w * h * 4 + 54), 0, 0, 54};
    auto name = std::wstring(prefix) + std::to_wstring(dpi) + L".bmp";
    auto file = _wfopen(name.c_str(), L"wb");
    if (!file)
      return false;
    fwrite(&header, 14, 1, file);
    fwrite(&bi.bmiHeader, 40, 1, file);
    ok = fwrite(pixels, 4, w * h, file) == size_t(w * h);
    fclose(file);
  }
  SelectObject(dc, old);
  DeleteObject(b);
  DeleteDC(dc);
  return ok;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arg, int) {
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return 1;
  Panel p;
  p.lab = true;
  p.status = L"操作テスト  /  合成データ";
  p.hide = []() { PostQuitMessage(0); };
  p.pause = [&]() {
    p.dark = !p.dark;
    p.refresh();
  };
  p.activate = [&](int) {
    p.detail = !p.detail;
    p.refresh();
  };
  p.reload = [&]() {
    p.rows.clear();
    p.detail = false;
    const wchar_t *texts[] = {
        L"本日の議事録を共有します。",
        L"https://example.org/design/quick-panel",
        L"レビュー用の資料を更新しました。",
        L"const auto result = store.read(id);",
        L"次回の打ち合わせは金曜日の午前です。",
        L"仕様書  /  検索とキーボード操作",
        L"すべての変更点を確認しました。",
        L"Release build  •  x64",
        L"長い日本語の文章と英数字を含む表示の省略処理を検査します。"};
    wchar_t q[257]{};
    if (p.search)
      GetWindowText(p.search, q, 257);
    for (int i = 0; i < 36; i++) {
      Entry r{i + 1, texts[i % 9],
              L"メモ   ·   " + std::to_wstring(i + 1) + L" 分前"};
      if (p.tab == 1) {
        r.image = std::make_shared<Image>(sample());
        r.title = L"風景 " + std::to_wstring(i + 1);
        r.note = L"96 × 64";
      }
      if (p.tab == 2) {
        r.title = L"資料_" + std::to_wstring(i + 1) + L".zip";
        r.note = i % 2 ? L"切り取り  ·  1 件" : L"コピー  ·  1 件";
      }
      if (p.tab == 3) {
        r.note = r.title;
        r.title = L"返信例 " + std::to_wstring(i + 1);
      }
      if (r.title.find(q) != std::wstring::npos)
        p.rows.push_back(r);
    }
    p.select(0);
  };
  p.reload();
  if (!wcscmp(arg, L"--render")) {
    if (wide(utf8(L"日本語📎")) != L"日本語📎" || p.hit(30, 149) != policy::Hit{policy::Area::row, 0} ||
        p.hit(425, 65) != policy::Hit{policy::Area::tab, 3})
      return 2;
    for (int d : {96, 120, 144, 192}) {
      p.tab = d == 96 ? 0 : d == 120 ? 1 : d == 144 ? 2 : 3;
      p.reload();
      p.dark = d == 120 || d == 192;
      if (!draw(p, d))
        return 3;
      if (p.hit(350, 67) != policy::Hit{policy::Area::button, 50} ||
          p.hit(14, 145).area != policy::Area::outside)
        return 21;
    }
    p.select(35);
    if (p.first != 27 || p.hit(33, 447) != policy::Hit{policy::Area::row, 35})
      return 4;
    p.select(0);
    p.key(VK_DOWN);
    auto valid = sample();
    if (!parse_image(valid.bytes, Encoding::dib) ||
        parse_image(valid.bytes, Encoding::dib_v5))
      return 7;
    valid.bytes.resize(42);
    if (parse_image(valid.bytes, Encoding::dib) ||
        parse_image(valid.bytes, Encoding::png))
      return 8;
    if (p.index != 1)
      return 5;
    p.tab = 1;
    p.reload();
    p.detail = true;
    int unintended = 0;
    auto oldActivate = p.activate;
    p.activate = [&](int) { ++unintended; };
    p.key('2');
    p.key(VK_DELETE);
    p.activate = oldActivate;
    if (unintended)
      return 23;
    if (p.index || !p.detail)
      return 22;
    p.detail = false;
    p.tab = 3;
    p.create();
    if (!p.hwnd || !p.search)
      return 9;
    SendMessage(p.hwnd, WM_LBUTTONDOWN, MK_LBUTTON,
                MAKELPARAM(MulDiv(150, p.dpi, 96), MulDiv(68, p.dpi, 96)));
    SendMessage(p.hwnd, WM_LBUTTONUP, 0,
                MAKELPARAM(MulDiv(150, p.dpi, 96), MulDiv(68, p.dpi, 96)));
    if (p.tab != 1)
      return 10;
    if (p.rows.size() != 36)
      return 13;
    // Synthetic Win32 input through the real window, no OS clipboard writes.
    // No requirement for a visible interactive desktop on the build machine.
    for (int type : {0,1,2}) {
      p.tab = type;
      p.reload();
      p.action(56);
      if (!p.batch.active()) return 24;
      p.key(VK_SPACE);
      if (!p.batch.has(p.selected()) || p.batch.ids.size()!=1) return 25;
      p.key(VK_RETURN);
      if (!p.batch.ids.empty()) return 26;
      p.action(141);
      if (p.batch.ids.size()!=36) return 27;
      int received=0;
      p.command=[&](int id){received=id;};
      for(int dpi:{96,120,144,192}) {
        if(!draw(p,dpi,type==0 ? L"text-batch-" : type==1 ? L"images-batch-" : L"files-batch-")) return 34;
        for (int n=0;n<3;++n) {
          const auto box=p.grid.action(n,5,1);
          const auto hit=p.hit(box.x+box.w/2,box.y+box.h/2);
          if(type) {
            if(hit.area==policy::Area::button) return 35;
            p.action(148+n); if(received) return 36;
          } else {
            if(hit!=policy::Hit{policy::Area::button,148+n}) return 37;
            const auto coords=MAKELPARAM(MulDiv(box.x+box.w/2,dpi,96),MulDiv(box.y+box.h/2,dpi,96));
            received=0;
            SendMessage(p.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,coords);
            SendMessage(p.hwnd,WM_LBUTTONUP,0,coords);
            if(received!=148+n) return 38;
          }
        }
      }
      received=0;
      p.ephemeral=true;
      p.action(148); p.action(149); p.action(150);
      if(received) return 39;
      p.ephemeral=false;
      p.key(VK_DELETE);
      p.action(148); p.action(149); p.action(150);
      if(received) return 40;
      p.command={};
      if (!p.batch.confirm) return 28;
      p.key(VK_ESCAPE);
      if (!p.batch.active() || p.batch.confirm || p.batch.ids.size()!=36) return 29;
      p.key(VK_ESCAPE);
      if (p.batch.active()) return 30;
      // A reversed range must never leave the first forward span marked.
      p.rangeGesture=ui::RangeGesture{p.batch,p.rows[2].id};
      p.rangeTo(8);
      if (p.batch.ids.size()!=7) return 31;
      p.rangeTo(0);
      if (p.batch.ids.size()!=3 || !p.batch.has(p.rows[0].id)) return 32;
      p.cancelRange();
      if (p.batch.active()) return 33;
    }
    p.form(ui::Workspace::comparison,L"行差分",L"-1  変更前\r\n+1  変更後");
    if (!(GetWindowLongPtr(p.fields[2],GWL_STYLE)&ES_READONLY) ||
        !draw(p,96,L"comparison-")) return 41;
    p.form(4,L"編集",L"入力");
    if (GetWindowLongPtr(p.fields[2],GWL_STYLE)&ES_READONLY) return 42;
    for (int dpi : {96,120,144,192}) {
      p.dark=dpi==96 || dpi==144;
      p.form(ui::Workspace::shortcut,L"呼び出しキーを変更",L"",L"Ctrl+Alt+Shift+F11");
      if (p.field(0)!=L"Ctrl+Alt+Shift+F11" || !draw(p,dpi,L"shortcut-")) return 43;
      p.form(ui::Workspace::consent,L"画像の文字を自動で検索登録");
      if (!draw(p,dpi,L"ocr-consent-")) return 44;
      auto b=p.grid.action(1,2,0);
      if (p.hit(b.x+b.w/2,b.y+12)!=policy::Hit{policy::Area::button,91}) return 45;
      auto trigger=p.grid.option(1);
      if (p.hit(trigger.x+10,trigger.y+10)==policy::Hit{policy::Area::button,91}) return 46;
    }
    p.form(0,L"");
    p.tab=1;
    p.reload();
    SetWindowText(p.search, L"該当なし");
    if (!p.rows.empty())
      return 11;
    SetWindowText(p.search, L"風景 2");
    if (p.rows.size() != 11)
      return 12;
    DestroyWindow(p.hwnd);
    return 0;
  }
  p.create();
  if (!p.hwnd || !p.search)
    return 6;
  p.show();
  return p.run();
}
