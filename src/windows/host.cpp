#include "worker.hpp"
#include "incoming.hpp"
#include "bmp_output.hpp"
#include <clipvionyx/core/ram_search.hpp>
#include "shortcut.hpp"
#include <clipvionyx/core/ocr_index.hpp>
#include "text_batch.hpp"
#include "tools.hpp"
#include "image_shelf_io.hpp"
#include "local_translation.hpp"
#include <sstream>
#include <algorithm>
#include <array>
#include <future>
#include <roapi.h>
#include "../core/processing.hpp"
#include <chrono>
#include <commctrl.h>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <objbase.h>
#include <shellapi.h>
#include <thread>
namespace clipvionyx {
constexpr UINT tray = WM_APP + 1;
static std::wstring description(const Files &f) {
  std::wstring out;
  for (const auto &item : f.items)
    out += wide(item.path) + L"\n";
  return out;
}
class Host {
public:
  Panel p;
  Destination target;
  NOTIFYICONDATA icon{sizeof(icon)};
  std::vector<std::wstring> excluded;
  policy::CaptureSession intake, ocrGate;
  policy::Permission captureOcr;
  void resetIndex(DWORD baseline) {
    captureOcr.reset();
    const bool enabled=autoOcr && !closing && !temporary && !paused;
    ocrGate.reset(enabled ? policy::Storage::history : policy::Storage::stopped,baseline);
    indexer.reset(enabled, english);
  }
  void resetCapture() {
    cancelDrop();
    if(dropPage()||p.page==ui::Workspace::dropReport)p.form(0,L"");
    const auto baseline=GetClipboardSequenceNumber();
    resetIndex(baseline);
    KillTimer(p.hwnd, 1);
    intake.reset(paused ? policy::Storage::stopped
                        : temporary ? policy::Storage::ram : policy::Storage::history,
                 baseline);
    tries = 0;
  }
  int tries = 0, generation = 0, pending = 0;
  bool paused = false, failed = false, hasTray = false, closing = false;
  size_t queuedBytes = 0;
  void quit() {
    closing = true;
    cancelRamSearch();
    paused = true;
    resetCapture();
    cancelPaste();
    if (!pending)
      PostQuitMessage(0);
    else
      status();
  }
  Library *library{};
#include "actions.inc"
#include "drop_session.inc"
  Worker worker;
  // Destroy/join this optional worker first; posted database callbacks own
  // only their ticket and text, never the image or the host.
  policy::OcrIndex indexer{
      [](const Image &im, bool en) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto hr = RoInitialize(RO_INIT_MULTITHREADED);
        if (FAILED(hr)) throw Failure{Error::unsupported};
        struct Finish { ~Finish() { RoUninitialize(); } } finish;
        return utf8(recognize(im,en));
      },
      [this](policy::IndexedText item) {
        // Behind history writes and interactive searches. Do not use a write slot.
        return worker.defer([item=std::move(item)](Store &db) -> Action {
          item.commit(db);
          return {};
        });
      }};
  void status() {
    p.monitored = !paused;
    p.hasError = failed;
    p.ephemeral = temporary;
    p.status = closing  ? L"保存後に終了"
               : paused ? L"監視停止"
               : failed ? L"保存・取得エラー"

               : pending ? L"保存中"
                         : L"監視中  /  暗号化なし";
    if (temporary && !paused && !failed)
      p.status = L"一時履歴  /  RAM";
    wcscpy_s(icon.szTip, (L"Clipvionyx  " + p.status).c_str());
    if (hasTray)
      Shell_NotifyIcon(NIM_MODIFY, &icon);
    p.refresh();
  }
  void issue() {
    failed = true;
    status();
    p.notify(L"処理に失敗しました。保存先と形式を確認");
  }
  void receive() {
    KillTimer(p.hwnd, 1);
    const auto ticket = intake.pending();
    if (!ticket || paused)
      return;
    auto result = capture(p.hwnd, ticket->sequence, excluded);
    if (!intake.active(*ticket))
      return;
    if (auto skip = std::get_if<Skip>(&result)) {
      if (*skip == Skip::busy && tries++ < 5 &&
          SetTimer(p.hwnd, 1, 15 * tries, nullptr))
        return;
      intake.finish(*ticket, 0);
      if (*skip != Skip::ignored)
        issue();
      return;
    }
    auto event = std::make_shared<Event>(std::move(std::get<Event>(result)));
    const auto route = intake.finish(*ticket, event->sequence);
    if (route == policy::Storage::stopped)
      return;
    size_t bytes = 0;
    if (auto s = std::get_if<std::string>(&event->payload))
      bytes = s->size();
    if (auto im = std::get_if<Image>(&event->payload))
      bytes = im->bytes.size();
    if (auto files = std::get_if<Files>(&event->payload))
      for (auto &item : files->items)
        bytes += item.name.size() + item.path.size();
    if (route == policy::Storage::ram) {
      if (bytes > 32 * 1024 * 1024) {
        issue();
        return;
      }
      memory.emplace_front(nextLocal--, std::move(event));
      size_t sum = 0;
      for (auto it = memory.begin(); it != memory.end(); ++it) {
        auto &data = it->second->payload;
        if (auto img = std::get_if<Image>(&data))
          sum += img->bytes.size();
        else if (auto t = std::get_if<std::string>(&data))
          sum += t->size();
        else
          for (auto &f : std::get<Files>(data).items)
            sum += f.path.size() + f.name.size();
        if (sum > 48 * 1024 * 1024 || std::distance(memory.begin(), it) >= 36) {
          memory.erase(it, memory.end());
          break;
        }
      }
      if (IsWindowVisible(p.hwnd) && !p.page && !p.detail)
        reload();
      return;
    }
    if (queuedBytes + bytes > 192u * 1024 * 1024) {
      issue();
      return;
    }
    if (!worker.submit(
            [this, event, bytes, permit=captureOcr](Store &db) {
              auto result = db.append(*event);
              bool ok = result.index() == 1;
              auto id = ok && std::holds_alternative<Image>(event->payload)
                            ? std::get<1>(result).id
                            : 0;
              return [this, ok, bytes, id, permit, original=(permit && id ? event : nullptr)] {
                if (original && !closing)
                  indexer.offer(permit,id,original);
                if (id && !closing)
                  worker.submit([this, id](Store &db) -> Action {
                    try {
                      library->thumb(db, id);
                    } catch (...) {
                    }
                    return {};
                  });
                queuedBytes -= bytes;
                --pending;
                if (closing && !pending) {
                  if (!ok || failed)
                    MessageBox(p.hwnd, L"一部の履歴を保存できませんでした。",
                               L"Clipvionyx", MB_ICONWARNING);
                  PostQuitMessage(0);
                  return;
                }
                if (!ok)
                  failed = true;
                status();
                if (ok && IsWindowVisible(p.hwnd) && !p.detail && !p.page)
                  p.reload();
              };
            },
            true)) {
      issue();
      return;
    }
    ++pending;
    queuedBytes += bytes;
    status();
  }
  void reload(bool pageStep=false) {
    if(!pageStep && !p.batch.carried.empty()) {
      p.batch.clear();
      p.notify(L"一覧が更新されたためページ横断選択を解除しました");
    }
    cancelRamSearch();
    wchar_t q[257]{};
    GetWindowText(p.search, q, 257);
    int token = ++generation, tab = p.tab;
    p.invalidateTargets();
    if (p.batch.tab != p.tab) p.batch = {};
    p.rows.clear();
    p.reset();
    p.detail = false;
    clearEdit();
    p.loading = false;
    if (temporary && tab != 3) {
      Query query{utf8(q),0,36,pinnedOnly,sourceFilter,
        dayEnd ? dayStart : period ? now()-period*86400000LL : 0,minChars,0,0,strictSearch,dayEnd};
      auto cancel=ramSearch=std::make_shared<std::atomic_bool>(false);
      p.select(0);p.loading=true;
      if(!worker.list([this,token,tab,cancel,events=memory,query=std::move(query)](Store &)->Action {
        search::RamFilter match(query);std::vector<Id> ids;
        for(const auto &[id,event]:events){
          if(*cancel)return {};
          if(match.matches(Kind(tab),*event,*cancel)) ids.push_back(id);
        }
        if(*cancel)return {};
        return [this,token,tab,cancel,ids=std::move(ids)]{
          if(*cancel||token!=generation||!temporary||closing||p.page||p.tab!=tab)return;
          p.loading=false;p.invalidateTargets();p.rows.clear();
          auto summary=[](const std::string &v){
            size_t n=std::min<size_t>(v.size(),240);
            while(n<v.size() && n && (static_cast<unsigned char>(v[n])&0xc0)==0x80)--n;
            return wide(std::string_view(v).substr(0,n));
          };
          for(Id id:ids){
            auto it=std::find_if(memory.begin(),memory.end(),[id](auto &item){return item.first==id;});
            if(it==memory.end())continue;
            auto &payload=it->second->payload;Entry row{id,L"",L"RAM"};
            if(auto t=std::get_if<std::string>(&payload))row.title=summary(*t);
            else if(auto im=std::get_if<Image>(&payload)){
              row.image=std::shared_ptr<Image>(it->second,im);row.title=L"一時画像";
            }else {
              const auto &f=std::get<Files>(payload);
              if(!f.items.empty())row.title=summary(f.items.front().path);
            }
            p.rows.push_back(std::move(row));
          }
          p.batch.reconcile(p.visibleIds());p.select(0);
        };
      })){p.loading=false;issue();}
      return;
    }
    p.select(0);
    p.loading = true;
    if (!worker.list([this, token, tab,
                        query = Query{utf8(q), tab == 3 ? 0 : before[tab], 36,
                                      pinnedOnly && tab != 3, sourceFilter,
                                      dayEnd ? dayStart : period ? now() - period * 86400000LL : 0,
                                      minChars, order,
                                      tab == 3 ? Id(pages[tab].size() * 36)
                                               : 0, strictSearch, dayEnd,snippetGroup}](Store &db) {
          std::vector<Entry> entries;
          bool ok = false;
          if (tab == 3) {
            auto result = db.snippets(query);
            if (auto rows = std::get_if<std::vector<Snippet>>(&result)) {
              ok = true;
              for (auto &r : *rows)
                entries.push_back({r.id,
                                   wide(r.name),
                                   wide(r.text),
                                   {},
                                   false,
                                   wide(r.group)});
            }
          } else {
            auto result = db.list(Kind(tab), query);
            if (auto rows = std::get_if<std::vector<Row>>(&result)) {
              ok = true;
              for (auto &r : *rows) {
                Entry e{r.id, tab==1 ? wide(ui::imageSummary(r.preview,query.contains,query.strict_search)) :
                                       wide(r.preview), wide(r.source), {}, r.pinned};
                time_t seconds = r.utc_ms / 1000;
                tm local{};
                wchar_t date[32]{};
                if (!localtime_s(&local, &seconds))
                  wcsftime(date, 32, L"%m/%d %H:%M", &local);
                if (tab == 0)
                  e.note = std::wstring(date) + L" " + e.note;
                if (tab == 2)
                  e.note =
                      std::wstring(r.operation == Operation::cut ? L"切り取り"
                                   : r.operation == Operation::copy ? L"コピー"
                                                                    : L"不明") +
                      L" · " + std::to_wstring(r.item_count) + L" 件";
                if (tab == 1)
                  e.note = std::to_wstring(r.width) + L" × " +
                           std::to_wstring(r.height);
                entries.push_back(std::move(e));
              }
            }
          }
          return [this, token, ok, entries = std::move(entries)]() mutable {
            if (token != generation)
              return;
            p.loading = false;
            if (!ok || entries.size() > 36) {
              issue();
              return;
            }

            int pos = 0;
            for (int i = 0; i < int(entries.size()); ++i) {
              if (entries[i].id == saved[p.tab])
                pos = i;
            }
            p.invalidateTargets();
            p.rows = std::move(entries);
            p.batch.arrive(p.visibleIds());
            p.select(pos);
            loadOne();
          };
        }))
      issue();
  }
  void loadOne() {
    if (p.tab != 1 || temporary)
      return;
    int token = generation;
    for (int i = 0; i < int(p.rows.size()); ++i)
      if (i < p.first || i >= p.first + p.lines())
        p.rows[i].image.reset();
    for (int i = p.first; i < std::min(int(p.rows.size()), p.first + p.lines());
         ++i) {
      if (p.rows[i].image || p.rows[i].note == L"画像を確認")
        continue;
      if (!worker.submit([this, token, i, id = p.rows[i].id](Store &db) {
            std::shared_ptr<Image> image;
            try {
              image = std::make_shared<Image>(library->thumb(db, id));
            } catch (...) {
            }
            return [this, token, i, image, id] {
              if (generation != token || p.detail || p.page || i < p.first ||
                  i >= p.first + p.lines() || i >= int(p.rows.size()) ||
                  p.rows[i].id != id)
                return;
              if (!image) {
                p.rows[i].note = L"画像を確認";
                p.refresh();
                loadOne();
                return;
              }
              size_t bytes = image->bytes.size();
              for (auto &e : p.rows)
                if (e.image)
                  bytes += e.image->bytes.size();
              if (bytes > 64 * 1024 * 1024)
                return;
              p.rows[i].image = image;
              p.refresh();
              loadOne();
            };
          }))
        issue();
      return;
    }
  }
  void show() {
    target = Destination::current();
    if (target.window == p.hwnd)
      target = {};
    if (!p.page && !p.detail)
      p.reload();
    p.show();
  }
  void hide() {
    if(dropPage()||p.page==ui::Workspace::dropReport){cancelDrop();p.form(0,L"");}
    if (!hasTray) {
      quit();
      return;
    }
    ++generation;
    cancelRamSearch();
    cancelPaste();
    p.invalidateTargets();
    p.batch = {};
    if (p.page == ui::Workspace::reading || p.page == ui::Workspace::comparison ||
        p.page == ui::Workspace::consent)
      p.form(0, L"");
    ShowWindow(p.hwnd, SW_HIDE);
    if (!p.page) {
      p.rows.clear();
      p.select(0);
      p.detail = false;
      clearEdit();
    }
  }
  void activate(int mode) {
    if (p.rows.empty())
      return;
    auto entry = p.rows[p.index];
    int tab = p.tab, token = generation;
    if (entry.id < 0) {
      auto it = std::find_if(memory.begin(), memory.end(),
                             [&](auto &v) { return v.first == entry.id; });
      if (it == memory.end())
        return;
      if (mode == 3) {
        memory.erase(it);
        reload();
        p.notify(L"削除しました");
        return;
      }
      if (mode == 2 || mode == 4) {
        p.notify(L"一時履歴は保存されません");
        return;
      }
      auto &data = it->second->payload;
      if (mode == 67) {
        dragOut(p.hwnd, it->second->payload);
        return;
      }
      if (tab == 2 || mode == 5) {
        if (tab == 1) {
          working = entry.image;
          activePicture = entry.id;
          p.invalidateTargets();
          p.detail = true;
          p.refresh();
        } else
          p.form(4,L"一時履歴",tab==0 ? wide(std::get<std::string>(data)) : description(std::get<Files>(data)));
      } else {
        DWORD n{};
        if (!publish(p.hwnd, data, &n)) {
          issue();
          return;
        }
        if (!mode && hasTray && target.window) {
          const auto dest = target;
          hide();
          if (dest.paste(n))
            return;
          p.reload();
          p.show();
        }
        p.notify(mode ? L"コピーしました" : L"貼付先を確認できず、コピーのみ完了");
      }
      return;
    }
    if(mode==3&&tab==3){pendingSnippetDelete=Snippet{entry.id,utf8(entry.group),utf8(entry.title),utf8(entry.note)};
      toolPage=20;p.options={{L"キャンセル",L"削除しません"},{L"この定型文を削除",entry.title}};
      p.form(6,L"削除の確認：定型文１件");return;}
    if (mode == 5 && tab == 3) {
      command(53);
      return;
    }
    if (mode >= 2 && mode <= 4) {
      if ((mode == 2 && tab == 3) || (mode == 4 && tab != 0))
        return;
      if (!worker.submit(
              [this, mode, tab, entry](Store &db) {
                Ack ack;
                if (mode == 2)
                  ack = db.pin(entry.id, !entry.pinned);
                else if (mode == 3)
                  ack = tab == 3 ? db.erase_snippet(entry.id)
                                 : db.erase(entry.id);
                else {
                  auto r = db.read(entry.id);
                  if (auto ev = std::get_if<Event>(&r))
                    if (auto body = std::get_if<std::string>(&ev->payload))
                      ack = db.save({0, "", utf8(entry.title), *body});
                }
                return this->ack(ack, mode == 3      ? L"削除しました"
                                      : mode == 4    ? L"定型文を登録しました"
                                      : entry.pinned ? L"ピンを解除しました"
                                                     : L"ピン留めしました");
              },
              true))
        issue();
      return;
    }
    if (!worker.submit([this, entry, token, tab, mode, rev = p.revision](Store &db) {
          auto payload = std::make_shared<Payload>();
          bool ok = tab == 3;
          if (ok)
            *payload = utf8(entry.note);
          else {
            auto r = db.read(entry.id);
            if (auto ev = std::get_if<Event>(&r)) {
              *payload = std::move(ev->payload);
              ok = true;
            }
          }
          return [this, entry, token, mode, ok, payload, rev] {
            if (token != generation || rev != p.revision || p.batch.active() ||
                p.rangeGesture || p.page || p.detail || p.selected() != entry.id)
              return;
            if (!ok) {
              issue();
              return;
            }
            if (mode == 67) {
              if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
                try {
                  dragOut(p.hwnd, *payload);
                } catch (...) {
                  issue();
                }
              }
              return;
            }
            if (auto f = std::get_if<Files>(payload.get())) {
              p.form(4, L"ファイルの操作記録", description(*f));
              return;
            }
            if (mode == 5) {
              if (auto img = std::get_if<Image>(payload.get())) {
                activePicture = entry.id;
                working = std::make_shared<Image>(std::move(*img));
                p.rows[p.index].image = working;
                p.invalidateTargets();
                p.detail = true;
                p.reset();
                p.refresh();
              } else
                p.form(
                    3, L"全文  /  編集後は新規履歴に保存",
                    wide(detail::lines(std::get<std::string>(*payload), true)));
              return;
            }
            DWORD sequence{};
            if (GetForegroundWindow() != p.hwnd || !publish(p.hwnd, *payload, &sequence)) {
              issue();
              return;
            }
            if (mode)
              p.notify(L"コピーしました");
            if (p.tab != 3) {
              auto stamp =
                  std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();
              if (!worker.submit(
                      [this, id = entry.id, stamp](Store &db) {
                        auto r = db.reused(id, stamp);
                        return [this, ok = r.index() == 1] {
                          if (!ok)
                            issue();
                        };
                      },
                      true))
                issue();
            }
            if (!mode) {
              auto dest = target;
              if (dest.window && hasTray) {
                hide();
                if (dest.paste(sequence))
                  return;
                p.reload();
                p.show();
              }
              p.notify(L"貼付先を確認できず、コピーのみ完了");
            }
          };
        }))
      issue();
  }
};
static LRESULT CALLBACK events(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR,
                               DWORD_PTR data) {
  auto &app = *reinterpret_cast<Host *>(data);
  static UINT taskbar = RegisterWindowMessage(L"TaskbarCreated");
  if (taskbar && m == taskbar) {
    app.hasTray = Shell_NotifyIcon(NIM_ADD, &app.icon) != FALSE;
    if (!app.hasTray)
      app.show();
    return 0;
  }
  switch (m) {
  case WM_APP + 4:
    app.issue();
    return 0;
  case WM_ACTIVATE:
    if (LOWORD(w) == WA_INACTIVE && !app.holdDropOpen() && app.hasTray && app.p.autoHide &&
        IsWindowVisible(h))
      app.hide();
    break;
  case WM_KEYDOWN:
    if (w == 'Q' && GetKeyState(VK_CONTROL) < 0) {
      app.quit();
      return 0;
    }
    break;
  case WM_CONTEXTMENU: {
    POINT pt{short(LOWORD(l)), short(HIWORD(l))};
    if (l == -1) {
      auto row = app.p.grid.row(app.p.index - app.p.first, app.p.step);
      pt = {MulDiv(row.x + 38, app.p.dpi, 96), MulDiv(row.y + 12, app.p.dpi, 96)};
      ClientToScreen(h, &pt);
    }
    POINT c = pt;
    ScreenToClient(h, &c);
    if (app.p.page || app.p.detail || app.p.batch.active() || app.p.rangeGesture || app.p.rows.empty())
      return 0;
    auto hit = l == -1 ? policy::Hit{policy::Area::row, app.p.index}
                       : app.p.hit(MulDiv(c.x, 96, app.p.dpi), MulDiv(c.y, 96, app.p.dpi));
    if (hit.area != policy::Area::row)
      return 0;
    app.p.select(hit.index);
    const auto target = app.p.intent(hit);
    auto menu = CreatePopupMenu();
    {
      if (app.p.tab != 2)
        AppendMenu(menu, MF_STRING, 2, L"コピーのみ	Ctrl+C");
      if (app.p.tab != 3)
        AppendMenu(menu, MF_STRING, 3,
                   app.p.rows[app.p.index].pinned ? L"ピン解除	Ctrl+P"
                                                  : L"ピン留め	Ctrl+P");
      if (app.p.tab == 0)
        AppendMenu(menu, MF_STRING, 5, L"定型文に登録	Ctrl+N");
      AppendMenu(menu, MF_STRING, 6, L"詳細	Space");
      AppendMenu(menu, MF_STRING, 4, L"削除	Del");
      AppendMenu(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenu(menu, MF_STRING, 7, app.p.dark ? L"ライト表示" : L"ダーク表示");
    AppendMenu(menu, MF_STRING, 8, L"終了	Ctrl+Q");
    auto cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y,
                              0, h, nullptr);
    DestroyMenu(menu);
    if (cmd == 7) {
      app.p.dark = !app.p.dark;
      try {
        app.savePrefs();
      } catch (...) {
        app.issue();
      }
      app.p.refresh();
    } else if (cmd == 8)
      app.quit();
    else if (cmd > 0 && target.matches(app.p.intent(hit)) &&
             app.p.selected() == target.record && IsWindowVisible(h))
      app.p.action(cmd - 1);
    return 0;
  }
  case WM_CLIPBOARDUPDATE: {
    auto seq = GetClipboardSequenceNumber();
    // Consent must predate the clipboard content, not just its notification.
    // With no known sequence, the first observation forms the baseline.
    const auto eligible=app.ocrGate.observe(seq);
    if (eligible) app.ocrGate.finish(*app.ocrGate.pending(),seq);
    if (app.intake.observe(seq)) {
      // A retry cannot inherit consent given after this clipboard event.
      app.captureOcr = eligible ? app.indexer.capture() : nullptr;
      app.tries = 0;
      app.receive();
    }
    return 0;
  }
  case WM_TIMER:
    if (w == 2) {
      app.sendReserved();
      return 0;
    }
    if (w == 1) {
      app.receive();
      return 0;
    }
    break;
  case done:
    app.worker.complete();
    return 0;
  case WM_HOTKEY:
    if (!app.closing && app.summon.matches(int(w),LOWORD(l),HIWORD(l)))
      app.show();
    return 0;
  case tray:
    if (l == WM_LBUTTONUP)
      app.show();
    if (l == WM_RBUTTONUP) {
      POINT pt;
      GetCursorPos(&pt);
      auto menu = CreatePopupMenu();
      AppendMenu(menu, MF_STRING, 1, L"履歴を開く");
      AppendMenu(menu, MF_STRING, 2,
                 app.paused ? L"監視を再開" : L"監視を停止");
      AppendMenu(menu, MF_STRING, 4, L"ファイルのドロップ受付");
      AppendMenu(menu, MF_STRING, 3, L"終了");
      SetForegroundWindow(h);
      auto cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x,
                                pt.y, 0, h, nullptr);
      DestroyMenu(menu);
      if (cmd == 1)
        app.show();
      if (cmd == 2)
        app.p.pause();
      if (cmd == 3)
        app.quit();
      if (cmd == 4){app.show();app.openDrop();}
    }
    return 0;
  }
  return DefSubclassProc(h, m, w, l);
}
int start() {
  namespace fs = std::filesystem;
  wchar_t path[32768];
  auto len = GetModuleFileName(nullptr, path, 32768);
  if (!len || len >= 32768)
    return 1;
  auto root = fs::path(path).parent_path();
  auto dir = root / L"data";
  std::error_code ec;
  fs::create_directory(dir, ec);
  if (ec || (GetFileAttributes(dir.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
    return 2;
  auto lock = CreateFile(
      (dir / L"instance.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
      FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (lock == INVALID_HANDLE_VALUE)
    return 3;
  struct Release {
    HANDLE h;
    ~Release() { CloseHandle(h); }
  } release{lock};
  Library library(dir);
  auto opened = open_store(utf8(dir.native()), &library);
  if (opened.index() != 1)
    return 4;
  library.recover();
  Host app;
  app.library = &library;
  auto exclude = root / L"exclude.txt";
  if (fs::exists(exclude)) {
    std::ifstream input(exclude);
    for (std::string line; std::getline(input, line);) {
      if (line.starts_with("\xef\xbb\xbf"))
        line.erase(0, 3);
      if (line.empty())
        continue;
      auto name = wide(line);
      if (name.empty())
        return 5;
      app.excluded.push_back(name);
    }
    if (!input.eof())
      return 5;
  }
  app.prefs();
  auto initial = std::get<1>(opened)->limits();
  if (initial.index())
    app.limits = std::get<1>(initial);
  auto &p = app.p;
  p.create();
  auto h = p.hwnd;
  if (!h || !p.search || !p.fields[0] || !p.fields[1] || !p.fields[2] || !p.fields[3] || !p.fields[4] || !SetWindowSubclass(h, events, 1, (DWORD_PTR)&app))
    return 6;
  incoming::Registration registration;
  app.dropRegistered=registration.bind(h,[&]{return app.canDrop();},[&](std::vector<std::wstring> files){return app.stageDrop(std::move(files));});
  app.worker.start(h, std::move(std::get<1>(opened)));
  p.remember = [&] { app.saved[p.tab] = p.rows[p.index].id; };
  p.command = [&](int id) {
    try {
      if (id == 98) {
        p.batch.clear();
        if (!GetWindowTextLength(p.search)) {
          app.sourceFilter.clear();
          app.minChars = 0;
          app.period = 0;
          app.pinnedOnly = false;
        }
        app.before[p.tab] = 0;
        app.pages[p.tab].clear();
        app.reload();
      } else
        app.command(id);
    } catch (...) {
      p.notify(L"処理できません。入力内容と保存先を確認");
    }
  };
  p.activate = p.command;
  p.hide = [&] { app.hide(); };
  p.reload = [&] { app.reload(); };
  p.viewport = [&] { app.loadOne(); };
  p.pause = [&] {
    if (app.closing)
      return;
    app.paused = !app.paused;
    if (!app.paused)
      app.failed = false;
    app.resetCapture();
    app.status();
  };
  auto &i = app.icon;
  i.hWnd = h;
  i.uID = 1;
  i.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  i.hIcon = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(101));
  i.uCallbackMessage = tray;
  wchar_t desktopName[256]{};
  DWORD n = 0;
  bool standardDesktop =
      GetUserObjectInformation(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME,
                               desktopName, sizeof(desktopName), &n) &&
      !_wcsicmp(desktopName, L"Default");
  app.hasTray = standardDesktop && Shell_NotifyIcon(NIM_ADD, &i) != FALSE;
  app.paused = !app.hasTray;
  app.resetCapture();
  if (!AddClipboardFormatListener(h)) {
    Shell_NotifyIcon(NIM_DELETE, &i);
    return 8;
  }
  if (app.hasTray) {
    if (app.bind(1,app.summon.value)) app.summon.active=1;
    else p.notify(L"キー未登録。設定で変更できます");
  }
  app.status();
  app.show();
  int result = p.run();
  RemoveClipboardFormatListener(h);
  UnregisterHotKey(h, 1);
  UnregisterHotKey(h, 2);
  Shell_NotifyIcon(NIM_DELETE, &i);
  return result;
}
} // namespace clipvionyx
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  if (FAILED(OleInitialize(nullptr)))
    return 10;
  int rc = 1;
  try {
    rc = clipvionyx::start();
  } catch (...) {
    rc = 11;
  }
  if (rc)
    MessageBox(
        nullptr,
        L"起動できません。保存先、除外設定、二重起動を確認してください。",
        L"Clipvionyx", MB_ICONERROR);
  OleUninitialize();
  return rc;
}
