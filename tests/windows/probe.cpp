// Standalone SQLite toolchain probe. No product schema or Store implementation.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <sqlite3.h>
#include <string>
#include <vector>
#include <windows.h>
namespace fs = std::filesystem;
int main(int argc, char **argv) {
  sqlite3 *db = nullptr;
  if (argc == 2 && std::string(argv[1]) == "--child") {
    if (fs::exists("probe.db") || sqlite3_open("probe.db", &db))
      return 1;
    if (sqlite3_exec(db,
                     "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; CREATE "
                     "TABLE sample(x);",
                     nullptr, nullptr, nullptr))
      return 2;
    std::vector<double> ms;
    for (int i = 0; i < 100; i++) {
      auto begin = std::chrono::steady_clock::now();
      if (sqlite3_exec(db,
                       "BEGIN; INSERT INTO sample VALUES('合成📎'); COMMIT;",
                       nullptr, nullptr, nullptr))
        return 3;
      ms.push_back(std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - begin)
                       .count());
    }
    if (!fs::exists("probe.db-wal"))
      return 4;
    std::sort(ms.begin(), ms.end());
    printf("SQLite synthetic 100 commits ms p50 %.3f p95 %.3f max %.3f\n",
           ms[49], ms[94], ms[99]);
    fflush(stdout);
    if (sqlite3_exec(db, "BEGIN; INSERT INTO sample VALUES('pending');",
                     nullptr, nullptr, nullptr))
      return 5;
    TerminateProcess(GetCurrentProcess(), 71);
    return 6;
  }
  wchar_t exe[32768];
  if (!GetModuleFileName(nullptr, exe, 32768))
    return 7;
  auto dir =
      fs::current_path() / (L"probe-" + std::to_wstring(GetCurrentProcessId()));
  if (!fs::create_directory(dir))
    return 8;
  STARTUPINFO si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  wchar_t command[] = L"probe --child";
  if (!CreateProcess(exe, command, nullptr, nullptr, TRUE, 0, nullptr,
                     dir.c_str(), &si, &pi))
    return 9;
  DWORD code = 0;
  if (WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0 ||
      !GetExitCodeProcess(pi.hProcess, &code) || code != 71)
    return 10;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  auto path = dir / L"probe.db";
  if (sqlite3_open16(path.c_str(), &db))
    return 11;
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT count(*),sum(x='合成📎') FROM sample", -1,
                         &stmt, nullptr) ||
      sqlite3_step(stmt) != SQLITE_ROW || sqlite3_column_int(stmt, 0) != 100 ||
      sqlite3_column_int(stmt, 1) != 100)
    return 12;
  sqlite3_finalize(stmt);
  if (sqlite3_close(db))
    return 13;
  fs::remove(path);
  fs::remove(dir);
  return 0;
}
