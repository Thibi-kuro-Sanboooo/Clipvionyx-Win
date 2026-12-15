#include <chrono>
#include <clipvionyx/core/store.hpp>
#include <cstdio>
#include <filesystem>
#include <sqlite3.h>
#include <string>
#include <vector>
#include <windows.h>
namespace fs = std::filesystem;
struct Child {
  PROCESS_INFORMATION pi{};
  bool launch(const fs::path &exe, std::wstring args, std::wstring desk) {
    STARTUPINFO si{sizeof(si)};
    si.lpDesktop = desk.empty() ? nullptr : desk.data();
    auto command = L"\"" + exe.wstring() + L"\" " + args;
    return CreateProcess(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                         0, nullptr, exe.parent_path().c_str(), &si, &pi);
  }
  ~Child() {
    if (pi.hProcess) {
      if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT)
        TerminateProcess(pi.hProcess, 90);
      WaitForSingleObject(pi.hProcess, 5000);
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
    }
  }
};
static int count(const fs::path &dir, const char *sql) {
  sqlite3 *db = nullptr;
  auto file = (dir / L"data" / L"clipboard.db").u8string();
  int n = -1;
  if (sqlite3_open_v2((const char *)file.c_str(), &db, SQLITE_OPEN_READONLY,
                      nullptr) == SQLITE_OK) {
    sqlite3_stmt *s = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &s, nullptr) == SQLITE_OK &&
        sqlite3_step(s) == SQLITE_ROW)
      n = sqlite3_column_int(s, 0);
    sqlite3_finalize(s);
  }
  sqlite3_close(db);
  return n;
}
static bool awaitRows(const fs::path &dir, int n,
                      const char *sql = "SELECT count(*) FROM history") {
  for (int i = 0; i < 100; ++i) {
    if (count(dir, sql) == n)
      return true;
    Sleep(30);
  }
  return false;
}
int wmain(int argc, wchar_t **argv) {
  if (argc != 2)
    return 1;
  wchar_t self[32768];
  GetModuleFileName(nullptr, self, 32768);
  auto dir = fs::absolute(argv[1]);
  auto station = L"ClipvionyxQA" + std::to_wstring(GetCurrentProcessId());

  // A private desktop shares the station clipboard. Never read or write it
  // here. The product starts paused if there is no tray and the input desktop
  // is not ours.
  auto desktop =
      CreateDesktop(station.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
  if (!desktop || !SetThreadDesktop(desktop))
    return 4;
  auto loc =
      fs::path(self).parent_path() / L"runtime-test" / station / L"試験 先";
  if (!fs::create_directories(loc / L"data"))
    return 2;
  fs::copy_file(dir, loc / L"Clipvionyx.exe");
  using namespace clipvionyx;
  auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                 std::chrono::system_clock::now().time_since_epoch())
                 .count();
  {
    auto path = (loc / L"data").u8string();
    auto opened = open_store(std::string(path.begin(), path.end()));
    if (!opened.index())
      return 10;
    auto &db = *std::get<1>(opened);
    if (!db.append({now, 1, "QA", Origin::edited,
                    std::string("実行試験📎\r\npreview")})
             .index())
      return 11;
    BITMAPINFOHEADER dib{40, 2, 2, 1, 32};
    std::vector<BYTE> pixels(56, 0x70);
    memcpy(pixels.data(), &dib, 40);
    if (!db.append({now, 2, "QA", Origin::edited,
                    Image{Encoding::dib, 2, 2, pixels}})
             .index())
      return 12;
    if (!db.append(
               {now, 3, "QA", Origin::edited,
                Files{Operation::copy, {{"synthetic.zip", "synthetic.zip"}}}})
             .index())
      return 13;
  }
  auto window = [&](Child &child) -> HWND {
    for (int i = 0; i < 160; i++) {
      auto h = FindWindow(L"ClipvionyxPanel", nullptr);
      DWORD pid = 0;
      GetWindowThreadProcessId(h, &pid);
      if (pid == child.pi.dwProcessId && IsWindowVisible(h))
        return h;
      Sleep(50);
    }
    return nullptr;
  };
  for (int pass = 0; pass < 2; pass++) {
    if (pass) {
      auto moved = loc.parent_path() / L"移動 後";
      fs::rename(loc, moved);
      loc = moved;
    }
    Child app;
    if (!app.launch(loc / L"Clipvionyx.exe", L"", station))
      return 14;
    auto h = window(app);
    if (!h)
      return 15;
    Sleep(450);
    if (!awaitRows(loc, 3) ||
        count(loc, "SELECT count(*) FROM content WHERE "
                   "body='実行試験📎'||char(13,10)||'preview'") != 1)
      return 16;
    if (count(loc, "SELECT pinned FROM history WHERE kind=0") != pass)
      return 17;
    SendMessage(h, WM_KEYDOWN, VK_SPACE, 0);
    Sleep(200);
    if (count(loc, "SELECT count(*) FROM snippets") != 0)
      return 18;
    SendMessage(h, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessage(h, WM_KEYDOWN, VK_F2, 0);
    if (!awaitRows(loc, 1 - pass, "SELECT pinned FROM history WHERE kind=0"))
      return 19;
    if (pass) {
      for (int i = 0; i < 3; i++) {
        SendMessage(h, WM_KEYDOWN, VK_TAB, 0);
        Sleep(220);
      }
      PostMessage(h, WM_CLOSE, 0, 0);
      if (WaitForSingleObject(app.pi.hProcess, 5000) != WAIT_OBJECT_0)
        return 20;
      DWORD rc = 1;
      GetExitCodeProcess(app.pi.hProcess, &rc);
      if (rc)
        return 21;
    }
    // First run ends abruptly in Child after observing a committed pin.
  }
  return 0;
}
