#include "clipboard.hpp"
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
constexpr UINT tray = WM_APP + 1, done = WM_APP + 2;
using Action = std::function<void()>;
using Job = std::function<Action(Store &)>;
class Worker {
  std::mutex lock;
  std::condition_variable ready;
  std::deque<Job> writes, reads;
  std::deque<Action> results;
  bool stop = false;
  std::thread thread;

public:
  void start(HWND window, std::unique_ptr<Store> db) {
    thread = std::thread([this, window, store = std::move(db)] {
      for (;;) {
        std::unique_lock guard(lock);
        ready.wait(guard,
                   [&] { return stop || !writes.empty() || !reads.empty(); });
        if (stop && writes.empty())
          return;
        auto &queue = writes.empty() ? reads : writes;
        auto job = std::move(queue.front());
        queue.pop_front();
        guard.unlock();
        auto action = job(*store);
        guard.lock();
        results.push_back(std::move(action));
        PostMessage(window, done, 0, 0);
      }
    });
  }
  bool submit(Job job, bool write = false) {
    std::lock_guard guard(lock);
    auto &q = write ? writes : reads;
    if (q.size() >= 8)
      return false;
    q.push_back(std::move(job));
    ready.notify_one();
    return true;
  }
  void complete() {
    std::deque<Action> out;
    {
      std::lock_guard guard(lock);
      out.swap(results);
    }
    for (auto &a : out)
      if (a)
        a();
  }
  ~Worker() {
    {
      std::lock_guard guard(lock);
      stop = true;
      ready.notify_one();
    }
    if (thread.joinable())
      thread.join();
  }
};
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
  DWORD seq = 0;
  int tries = 0, generation = 0, pending = 0;
  bool paused = false, failed = false;
  Worker worker;
  void status() {
    p.status = failed    ? L"保存・取得エラー"
               : paused  ? L"監視停止"
               : pending ? L"保存中"
                         : L"監視中  /  暗号化なし";
    wcscpy_s(icon.szTip, (L"Clipvionyx  " + p.status).c_str());
    Shell_NotifyIcon(NIM_MODIFY, &icon);
    p.refresh();
  }
  void issue() {
    failed = true;
    status();
  }
  void receive() {
    KillTimer(p.hwnd, 1);
    if (paused)
      return;
    auto result = capture(p.hwnd, seq, excluded);
    if (auto skip = std::get_if<Skip>(&result)) {
      if (*skip == Skip::busy && tries++ < 5 &&
          SetTimer(p.hwnd, 1, 15 * tries, nullptr))
        return;
      if (*skip != Skip::ignored)
        issue();
      return;
    }
    auto event = std::make_shared<Event>(std::move(std::get<Event>(result)));
    if (!worker.submit(
            [this, event](Store &db) {
              bool ok = std::holds_alternative<Committed>(db.append(*event));
              return [this, ok] {
                --pending;
                if (!ok)
                  failed = true;
                status();
                if (ok && IsWindowVisible(p.hwnd) && !p.detail)
                  p.reload();
              };
            },
            true)) {
      issue();
      return;
    }
    ++pending;
    status();
  }
  void reload() {
    wchar_t q[257]{};
    GetWindowText(p.search, q, 257);
    int token = ++generation, tab = p.tab;
    p.rows.clear();
    p.detail = false;
    p.select(0);
    if (!worker.submit([this, token, tab, query = Query{utf8(q)}](Store &db) {
          std::vector<Entry> entries;
          bool ok = false;
          if (tab == 3) {
            auto result = db.snippets(query);
            if (auto rows = std::get_if<std::vector<Snippet>>(&result)) {
              ok = true;
              for (auto &r : *rows)
                entries.push_back({r.id, wide(r.name), wide(r.text)});
            }
          } else {
            auto result = db.list(Kind(tab), query);
            if (auto rows = std::get_if<std::vector<Row>>(&result)) {
              ok = true;
              for (auto &r : *rows) {
                Entry e{r.id, wide(r.preview), wide(r.source), {}, r.pinned};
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
            if (!ok || entries.size() > 36) {
              issue();
              return;
            }
            p.rows = std::move(entries);
            p.select(0);
            loadOne();
          };
        }))
      issue();
  }
  void loadOne() {
    if (p.tab != 1)
      return;
    int token = generation;
    for (int i = 0; i < int(p.rows.size()); ++i)
      if (i < p.first || i >= p.first + visible)
        p.rows[i].image.reset();
    for (int i = p.first; i < std::min(int(p.rows.size()), p.first + visible);
         ++i) {
      if (p.rows[i].image)
        continue;
      if (!worker.submit([this, token, i, id = p.rows[i].id](Store &db) {
            std::shared_ptr<Image> image;
            auto r = db.read(id);
            if (auto ev = std::get_if<Event>(&r))
              if (auto im = std::get_if<Image>(&ev->payload))
                image = std::make_shared<Image>(std::move(*im));
            return [this, token, i, image] {
              if (generation != token || i < p.first || i >= p.first + visible)
                return;
              if (!image) {
                issue();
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
    if (!IsWindowVisible(p.hwnd))
      target = Destination::current();
    p.reload();
    p.show();
  }
  void hide() {
    ++generation;
    ShowWindow(p.hwnd, SW_HIDE);
    p.rows.clear();
    p.select(0);
  }
  void activate(int mode) {
    if (p.rows.empty())
      return;
    auto entry = p.rows[p.index];
    int tab = p.tab, token = generation;
    if (mode == 3 &&
        MessageBox(p.hwnd, L"選択項目を削除しますか？", L"Clipvionyx",
                   MB_YESNO | MB_DEFBUTTON2) != IDYES)
      return;
    if (mode >= 2) {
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
                return [this, ok = ack.index() == 1] {
                  if (ok)
                    p.reload();
                  else
                    issue();
                };
              },
              true))
        issue();
      return;
    }
    if (!worker.submit([this, entry, token, tab, mode](Store &db) {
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
          return [this, entry, token, mode, ok, payload] {
            if (token != generation || p.rows.empty() ||
                p.rows[p.index].id != entry.id)
              return;
            if (!ok) {
              issue();
              return;
            }
            if (auto f = std::get_if<Files>(payload.get())) {
              p.rows[p.index].note = description(*f);
              p.detail = true;
              p.refresh();
              return;
            }
            if (mode == 5) {
              auto &row = p.rows[p.index];
              if (auto img = std::get_if<Image>(payload.get()))
                row.image = std::make_shared<Image>(std::move(*img));
              else
                row.title = wide(std::get<std::string>(*payload));
              p.detail = true;
              p.refresh();
              return;
            }
            if (GetForegroundWindow() != p.hwnd || !publish(p.hwnd, *payload)) {
              issue();
              return;
            }
            DWORD sequence = GetClipboardSequenceNumber();
            hide();
            if (!mode && !target.paste(sequence))
              MessageBox(
                  nullptr,
                  L"コピーのみ完了しました。貼り付け先を確認してください。",
                  L"Clipvionyx", MB_OK);
          };
        }))
      issue();
  }
};
static LRESULT CALLBACK events(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR,
                               DWORD_PTR data) {
  auto &app = *reinterpret_cast<Host *>(data);
  switch (m) {
  case WM_CLIPBOARDUPDATE: {
    auto seq = GetClipboardSequenceNumber();
    if (!app.paused && seq != app.seq) {
      app.seq = seq;
      app.tries = 0;
      app.receive();
    }
    return 0;
  }
  case WM_TIMER:
    if (w == 1) {
      app.receive();
      return 0;
    }
    break;
  case done:
    app.worker.complete();
    return 0;
  case WM_HOTKEY:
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
        PostQuitMessage(0);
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
  auto opened = open_store(utf8(dir.native()));
  if (opened.index() != 1)
    return 4;
  Host app;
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
  auto &p = app.p;
  p.create();
  auto h = p.hwnd;
  if (!h || !p.search || !SetWindowSubclass(h, events, 1, (DWORD_PTR)&app))
    return 6;
  app.worker.start(h, std::move(std::get<1>(opened)));
  p.activate = [&](int m) { app.activate(m); };
  p.hide = [&] { app.hide(); };
  p.reload = [&] { app.reload(); };
  p.viewport = [&] { app.loadOne(); };
  p.pause = [&] {
    app.paused = !app.paused;
    KillTimer(h, 1);
    app.status();
  };
  auto &i = app.icon;
  i.hWnd = h;
  i.uID = 1;
  i.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  i.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
  i.uCallbackMessage = tray;
  if (!Shell_NotifyIcon(NIM_ADD, &i))
    return 7;
  if (!AddClipboardFormatListener(h)) {
    Shell_NotifyIcon(NIM_DELETE, &i);
    return 8;
  }
  if (!RegisterHotKey(h, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'V'))
    MessageBox(h, L"Ctrl+Alt+V は使用中です。トレイから開いてください。",
               L"Clipvionyx", MB_OK);
  app.status();
  int result = p.run();
  RemoveClipboardFormatListener(h);
  UnregisterHotKey(h, 1);
  Shell_NotifyIcon(NIM_DELETE, &i);
  return result;
}
} // namespace clipvionyx
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return 10;
  int rc = clipvionyx::start();
  if (rc)
    MessageBox(
        nullptr,
        L"起動できません。保存先、除外設定、二重起動を確認してください。",
        L"Clipvionyx", MB_ICONERROR);
  CoUninitialize();
  return rc;
}
