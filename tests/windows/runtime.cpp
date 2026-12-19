#include <chrono>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../../src/windows/layout.hpp"
#include <clipvionyx/core/store.hpp>
#include <cstdio>
#include <filesystem>
#include <sqlite3.h>
#include <string>
#include <stdexcept>
#include <vector>
#include <windows.h>
#include <psapi.h>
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
  fprintf(stderr,"wait DB expected=%d actual=%d query=%s\n",n,count(dir,sql),sql);
  return false;
}
// This executable only inspects its own synthetic data and private desktop.
static ULONGLONG started;
static const char* step="setup";
static HWND observed=nullptr;
static DWORD pid=0;
static int fail(int code,const char* expected) {
 RECT rect{}; if(observed)GetClientRect(observed,&rect);
 DWORD childExit=0; HANDLE child=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 bool haveExit=child&&GetExitCodeProcess(child,&childExit);if(child)CloseHandle(child);
 fprintf(stderr,"FAIL code=%d step=%s expected=%s elapsed_ms=%llu child=%lu exit=%lu known=%d client=%ldx%ld dpi=%u visible=%d\n",
  code,step,expected,GetTickCount64()-started,pid,childExit,int(haveExit),
  rect.right,rect.bottom,observed?GetDpiForWindow(observed):0,IsWindowVisible(observed));
 return code;
}
static int run(int argc, wchar_t **argv) {
  started=GetTickCount64(); setvbuf(stdout,nullptr,_IONBF,0);
  if (argc != 2)
    return fail(1,"one product executable argument");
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
    return fail(4,"private desktop");
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  auto loc =
      fs::path(self).parent_path() / L"runtime-test" / station / L"試験 先";
  if (!fs::create_directories(loc / L"data"))
    return fail(2,"new isolated data directory");
  fs::copy_file(dir, loc / L"Clipvionyx.exe");
  using namespace clipvionyx;
  auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                 std::chrono::system_clock::now().time_since_epoch())
                 .count();
  {
    auto path = (loc / L"data").u8string();
    auto opened = open_store(std::string(path.begin(), path.end()));
    if (!opened.index())
      return fail(10,"synthetic store opened");
    auto &db = *std::get<1>(opened);
    if (!db.append({now, 1, "QA", Origin::edited,
                    std::string("実行試験📎\r\npreview")})
             .index())
      return fail(11,"text seed");
    BITMAPINFOHEADER dib{40, 2, 2, 1, 32};
    std::vector<BYTE> pixels(56, 0x70);
    memcpy(pixels.data(), &dib, 40);
    auto captured=db.append({now, 2, "QA", Origin::edited,
                    Image{Encoding::dib, 2, 2, pixels}});
    if (!captured.index() || !db.annotate(std::get<1>(captured).id,"Ｔ i\r\nＢ　Ｏ").index())
      return fail(12,"annotated image seed");
    // A newer decoy makes an accidentally unfiltered result distinguishable.
    if(!db.append({now+1,4,"QA",Origin::edited,Image{Encoding::dib,2,2,pixels}}).index())
      return fail(44,"decoy seed");
    if (!db.append(
               {now, 3, "QA", Origin::edited,
                Files{Operation::copy, {{"synthetic.zip", "synthetic.zip"}}}})
             .index())
      return fail(13,"metadata seed");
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
      return fail(14,"child launch");
    pid=app.pi.dwProcessId;auto h = window(app);observed=h;
    if (!h)
      return fail(15,"visible panel");
    Sleep(450);
    if (!awaitRows(loc, 4) ||
        count(loc, "SELECT count(*) FROM content WHERE "
                   "body='実行試験📎'||char(13,10)||'preview'") != 1)
      return fail(16,"four rows and exact Unicode body");
    if (count(loc, "SELECT pinned FROM history WHERE kind=0") != pass)
      return fail(17,"prior pin preserved");
    SendMessage(h, WM_KEYDOWN, VK_SPACE, 0);
    Sleep(200);
    if (count(loc, "SELECT count(*) FROM snippets") != 0)
      return fail(18,"preview must not add snippets");
    SendMessage(h, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessage(h, WM_KEYDOWN, VK_F2, 0);
    if (!awaitRows(loc, 1 - pass, "SELECT pinned FROM history WHERE kind=0"))
      return fail(19,"F2 toggled committed pin");
    if (pass) {
      int view = 0;
      using clipvionyx::ui::Box;
      using clipvionyx::ui::Layout;
      auto click = [&](const char* name,auto target) {
        step=name;
        RECT r{};
        GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(nullptr);
        BITMAPINFO info{};
        info.bmiHeader = {40, r.right, -r.bottom, 1, 32};
        void *raw = nullptr;
        auto bmp =
            CreateDIBSection(dc, &info, DIB_RGB_COLORS, &raw, nullptr, 0);
        if(!dc||!bmp||!raw){fprintf(stderr,"step=%s screenshot unavailable winerr=%lu\n",step,GetLastError());
          if(bmp)DeleteObject(bmp);if(dc)DeleteDC(dc);throw std::runtime_error("private test screenshot allocation");}
        auto old = SelectObject(dc, bmp);
        BOOL ok = PrintWindow(h, dc, PW_CLIENTONLY);
        GdiFlush();
        auto size = r.right * r.bottom * 4;
        BITMAPFILEHEADER header{0x4d42, DWORD(size + 54), 0, 0, 54};
        auto path = L"screen" + std::to_wstring(view++) + L".bmp";
        if (auto f = _wfopen(path.c_str(), L"wb")) {
          fwrite(&header, 1, 14, f);
          fwrite(&info.bmiHeader, 1, 40, f);
          fwrite(raw, 1, size, f);
          fclose(f);
        }
        printf("step=%s screen=%d %ld x %ld DPI %d print %d\n", step,view-1,r.right, r.bottom,
               GetDpiForWindow(h), ok);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfo(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        auto area = mi.rcWork;
        int dpi = std::max(48, std::min({int(GetDpiForWindow(h)),
                            int((area.right - area.left) * 96 / 524),
                            int((area.bottom - area.top) * 96 / 484)}));
        auto g = Layout::fit((area.right - area.left) * 96 / dpi,
                             (area.bottom - area.top) * 96 / dpi);
        const auto box = target(g);
        const int x = box.x + box.w / 2, y = box.y + box.h / 2;
        SendMessage(h, WM_LBUTTONDOWN, MK_LBUTTON,
                    MAKELPARAM(MulDiv(x, dpi, 96), MulDiv(y, dpi, 96)));
        SendMessage(h, WM_LBUTTONUP, 0,
                    MAKELPARAM(MulDiv(x, dpi, 96), MulDiv(y, dpi, 96)));
        Sleep(300);
      };
      Sleep(400);
      // Open the actual image tab; send text to the visible search EDIT. F2
      // can only affect a matching selected row. No clipboard use or OCR API.
      click("image tab",[](const Layout &g) { return g.tab(1); });
      HWND search=nullptr;
      for(HWND it=GetWindow(h,GW_CHILD);it;it=GetWindow(it,GW_HWNDNEXT))
        if(IsWindowVisible(it)){wchar_t cls[32]{};GetClassNameW(it,cls,32);
          if(!_wcsicmp(cls,L"Edit")) {search=it;break;}}
      if(!search) return fail(40,"visible search EDIT");
      step="unmatched OCR search";
      // First prove a nonmatch does not pin, even if a stale request arrives.
      SendMessageW(search,WM_SETTEXT,0,(LPARAM)L"no-such-ocr-31415");
      Sleep(350);SendMessageW(h,WM_KEYDOWN,VK_F2,0);Sleep(100);
      if(count(loc,"SELECT pinned FROM history WHERE kind=1 AND seq=2")!=0) return fail(41,"no match kept pin 0");
      step="matched OCR search";SendMessageW(search,WM_SETTEXT,0,(LPARAM)L"tibo");
      // Selection is asynchronous; send one successful pin only. The newer
      // decoy must remain untouched throughout.
      Sleep(350);SendMessageW(h,WM_KEYDOWN,VK_F2,0);
      bool hit=awaitRows(loc,1,"SELECT pinned FROM history WHERE kind=1 AND seq=2");
      if(!hit || count(loc,"SELECT pinned FROM history WHERE kind=1 AND seq=4")!=0) return fail(43,"matching image pinned and decoy untouched");
      // Select the last option in the actual two-column filter layout.
      // Pick an arbitrary valid day of the previous month,
      // expect no row; remove just the calendar restriction and find it again.
      click("open filters",[](const Layout &g){return g.action(0,5,1);});
      click("open calendar",[](const Layout &g){return g.option(9);});
      click("previous month",[](const Layout &g){return g.action(0,3,0);});
      // Cell 10 is a valid day in every month, regardless of first weekday.
      click("select historical day",[](const Layout &g){return g.calendarDay(10);});
      SendMessageW(h,WM_KEYDOWN,VK_F2,0);Sleep(170);
      if(count(loc,"SELECT pinned FROM history WHERE kind=1 AND seq=2")!=1) return fail(45,"historical day must not alter pin");
      click("reopen filters",[](const Layout &g){return g.action(0,5,1);});
      click("reopen calendar",[](const Layout &g){return g.option(9);});
      click("clear calendar",[](const Layout &g){return g.action(2,3,0);});
      SendMessageW(h,WM_KEYDOWN,VK_F2,0);
      if(!awaitRows(loc,0,"SELECT pinned FROM history WHERE kind=1 AND seq=2") ||
         count(loc,"SELECT pinned FROM history WHERE kind=1 AND seq=4")!=0) return fail(46,"date cleared and decoy untouched");
      SendMessageW(search,WM_SETTEXT,0,(LPARAM)L"");
      click("text tab",[](const Layout &g) { return g.tab(0); });
      click("settings",[](const Layout &g) { return g.settings(); });
      click("toggle theme",[](const Layout &g) { return g.option(0); });
      if (!fs::exists(loc / L"preferences.txt"))
        return fail(25,"preferences saved");
      click("leave settings",[](const Layout &g) { return Box{g.width - 130, 54, 112, 31}; });
      click("snippets tab",[](const Layout &g) { return g.tab(3); });
      click("new snippet",[](const Layout &g) { return g.action(2,5,0); });
      std::vector<HWND> inputs;
      for (HWND it = GetWindow(h, GW_CHILD); it;
           it = GetWindow(it, GW_HWNDNEXT))
        if (IsWindowVisible(it))
          inputs.push_back(it);
      if (inputs.size() != 3)
        return fail(26,"three visible fields");
      for (int j = 0; j < 3; j++)
        SendMessage(inputs[j], WM_SETTEXT, 0,
                    (LPARAM)(j == 0   ? L"タイトル"
                             : j == 1 ? L"業務"
                                      : L"本文"));
      click("save snippet",[](const Layout &g) { return g.action(0,4,0); });
      if (!awaitRows(loc, 1, "SELECT count(*) FROM snippets"))
        return fail(27,"one saved snippet");
      click("edit snippet",[](const Layout &g) { return g.action(3,5,0); });
      click("leave editor",[](const Layout &g) { return Box{g.width - 130, 54, 112, 31}; });
      click("open delete confirmation",[](const Layout &g) { return g.action(4,5,0); });
      if (count(loc,"SELECT count(*) FROM snippets")!=1) return fail(47,"confirmation did not delete");
      click("cancel delete",[](const Layout &g){return g.option(0);});
      if(count(loc,"SELECT count(*) FROM snippets")!=1) return fail(48,"cancel retained snippet");
      click("reopen delete confirmation",[](const Layout &g){return g.action(4,5,0);});
      click("confirm selected deletion",[](const Layout &g){return g.option(1);});
      if (!awaitRows(loc, 0, "SELECT count(*) FROM snippets"))
        return fail(28,"confirmed deletion committed");
      for (int i = 0; i < 3; i++) {
        SendMessage(h, WM_KEYDOWN, VK_TAB, 0);
        Sleep(220);
      }
      if (GetEnvironmentVariable(L"CLIP_IDLE_TEST", nullptr, 0)) {
        ShowWindow(h, SW_HIDE);
        Sleep(1000);
        auto cpu = [&]() {
          FILETIME a{}, b{}, k{}, u{};
          GetProcessTimes(app.pi.hProcess, &a, &b, &k, &u);
          return (ULONGLONG(k.dwHighDateTime) << 32) + k.dwLowDateTime +
                 (ULONGLONG(u.dwHighDateTime) << 32) + u.dwLowDateTime;
        };
        auto start = cpu();
        auto tick = GetTickCount64();
        Sleep(300000);
        double usage = (cpu() - start) * 0.01 / (GetTickCount64() - tick) /
                       GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        PROCESS_MEMORY_COUNTERS_EX mem{};
        mem.cb = sizeof(mem);
        GetProcessMemoryInfo(app.pi.hProcess, (PROCESS_MEMORY_COUNTERS *)&mem,
                             sizeof(mem));
        std::vector<ULONG_PTR> buffer(131072);
        auto ws = (PSAPI_WORKING_SET_INFORMATION *)buffer.data();
        size_t priv = 0;
        if (QueryWorkingSet(app.pi.hProcess, ws,
                            DWORD(buffer.size() * sizeof(ULONG_PTR))))
          for (size_t i = 0; i < ws->NumberOfEntries; i++)
            if (!ws->WorkingSetInfo[i].Shared)
              ++priv;
        printf("hidden paused 300s CPU %.5f%% cores %lu private %zu privateWS "
               "%zu totalWS %zu\n",
               usage, GetActiveProcessorCount(ALL_PROCESSOR_GROUPS),
               mem.PrivateUsage, priv * 4096, mem.WorkingSetSize);
      }
      PostMessage(h, WM_CLOSE, 0, 0);
      if (WaitForSingleObject(app.pi.hProcess, 5000) != WAIT_OBJECT_0)
        return fail(20,"child stopped");
      DWORD rc = 1;
      GetExitCodeProcess(app.pi.hProcess, &rc);
      if (rc)
        return fail(21,"child exit 0");
    }
    // First run ends abruptly in Child after observing a committed pin.
  }
  return 0;
}

int wmain(int argc,wchar_t** argv){
  try{return run(argc,argv);}
  catch(const std::exception& e){fprintf(stderr,"runtime exception: %s\n",e.what());return fail(49,"test step completed");}
  catch(...){return fail(50,"test step completed without exception");}
}
