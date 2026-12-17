#include "../../src/windows/text_batch.hpp"
#include "../../src/core/assets.hpp"
#include <clipvionyx/core/runtime_policy.hpp>
#include "../../src/core/processing.hpp"
#include "../../src/core/snapshot.hpp"
#include <algorithm>
#include <chrono>
#include <clipvionyx/core/store.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sqlite3.h>
#include <stdexcept>
#ifdef __linux__
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace clipvionyx;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error("failed line " + std::to_string(__LINE__) +     \
                               ": " #x);                                       \
  } while (false)
template <class T> T ok(Result<T> r) {
  if (auto f = std::get_if<Failure>(&r))
    throw std::runtime_error("store error " + std::to_string(int(f->code)) +
                             " native " + std::to_string(f->native_code));
  return std::get<T>(std::move(r));
}
template <class T> bool failed(Result<T> r, Error e) {
  return r.index() == 0 && std::get<Failure>(r).code == e;
}
Event event(Payload p) {
  return {100, UINT32_MAX, "合成", Origin::edited, std::move(p)};
}
std::string path(const fs::path &p) {
  auto s = p.u8string();
  return {reinterpret_cast<const char *>(s.data()), s.size()};
}
Image dib(unsigned seed, unsigned width = 64, unsigned height = 64) {
  // Solid color packed BITMAPINFOHEADER, 32bpp.
  Image im{Encoding::dib, width, height, {}};
  im.bytes.resize(40 + width * height * 4);
  im.bytes[0] = 40;
  for (unsigned i = 0; i < 4; ++i) {
    im.bytes[4 + i] = static_cast<std::uint8_t>(width >> (8 * i));
    im.bytes[8 + i] = static_cast<std::uint8_t>(height >> (8 * i));
  }
  im.bytes[12] = 1;
  im.bytes[14] = 32;
  for (size_t i = 40; i < im.bytes.size(); i += 4) {
    im.bytes[i] = static_cast<std::uint8_t>(seed);
    im.bytes[i + 1] = static_cast<std::uint8_t>(seed >> 8);
    im.bytes[i + 3] = 255;
  }
  return im;
}
void scale(const std::string &dir) {
  auto db = ok(open_store(dir));
  ok(db->configure({0, 0, 0, 0, 0}));
  std::vector<double> saves;
  auto elapsed = [](auto t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
  };
  auto report = [](auto &v) {
    std::sort(v.begin(), v.end());
    std::cout << " p50=" << v[(v.size() - 1) / 2]
              << " p95=" << v[(v.size() * 95 - 1) / 100] << " ms\n";
  };
  for (int i = 1; i <= 100000; ++i) {
    auto e =
        event(std::string(i == 1 ? "唯一の検索結果" : "日本語 English 📎 ") +
              std::to_string(i));
    auto t = Clock::now();
    CHECK(ok(db->append(e)).id == i);
    saves.push_back(elapsed(t));
    if (i == 10000 || i == 100000) {
      CHECK(ok(db->usage()).texts == unsigned(i));
      std::vector<double> search;
      for (int j = 0; j < 40; ++j) {
        auto start = Clock::now();
        auto hits = ok(db->list(Kind::text, {"唯一の検索"}));
        search.push_back(elapsed(start));
        CHECK(hits.size() == 1 && hits.front().id == 1);
      }
      std::cout << i << " rare JP search";
      report(search);
    }
  }
  std::cout << "commit";
  report(saves);
  Id before = 0, total = 0;
  for (;;) {
    auto rows = ok(db->list(Kind::text, {"", before, 200}));
    if (rows.empty())
      break;
    for (auto &row : rows) {
      CHECK(row.id == 100000 - total);
      before = row.id;
      ++total;
    }
  }
  CHECK(total == 100000);
  for (unsigned i = 0; i < 1000; ++i)
    ok(db->append(event(dib(i))));
  CHECK(ok(db->usage()).images == 1000);
  auto page = ok(db->list(Kind::image, {"DIB"}));
  CHECK(page.size() == 36 &&
        std::get<Image>(ok(db->read(page[0].id)).payload).bytes ==
            dib(999).bytes);
  ok(db->configure({10000, 10, 0, 0, 0}));
  auto u = ok(db->usage());
  CHECK(u.texts == 10000 && u.images == 10);
  std::vector<double> images;
  for (unsigned i = 0; i < 20; ++i) {
    auto e = event(dib(i, 1920, 1080));
    auto t = Clock::now();
    auto id = ok(db->append(e)).id;
    images.push_back(elapsed(t));
    CHECK(std::get<Image>(ok(db->read(id)).payload).bytes ==
          std::get<Image>(e.payload).bytes);
  }
  std::cout << "1080p commit";
  report(images);
  CHECK(ok(db->usage()).image_bytes == 10 * (40 + 1920 * 1080 * 4));
}
void functional(const std::string &);
void extras(const std::string &);
void faults(const std::string &);
void policySuite(const std::string &);
void collectionSuite(const std::string &);
void recovery(const std::string &);
void textBatchSuite(const std::string &dir) {
  using namespace clipvionyx::ui;
  auto db=ok(open_store(dir));
  auto a=ok(db->append(event("行 1\n一"))).id;
  auto hidden=ok(db->append(event("別の履歴"))).id;
  auto b=ok(db->append(event("行 2\n二"))).id;
  auto c=ok(db->append(event("行 3\n三"))).id;
  db.reset(); db=ok(open_store(dir));
  auto displayed=[&] {
    Batch::Ids ids;
    for (auto &row : ok(db->list(Kind::text,{"行"}))) ids.push_back(row.id);
    return ids;
  };
  auto read=[&](Id id) { return db->read(id); };
  auto page=displayed();
  CHECK((page==Batch::Ids{c,b,a}));
  Batch selection; selection.enter(0); selection.toggle(b); selection.toggle(c);
  auto plan=planText(selection,page,TextAction::down,false);
  CHECK(plan && collectText(*plan,read).value=="行 3\n三\r\n行 2\n二");
  auto up=planText(selection,page,TextAction::up,false);
  CHECK(up && collectText(*up,read).value=="行 2\n二\r\n行 3\n三");
  auto diff=planText(selection,page,TextAction::compare,false);
  CHECK(diff && collectText(*diff,read).value=="-1  行 3\r\n-2  三\r\n+1  行 2\r\n+2  二");
  CHECK(ok(db->usage()).texts==4);
  ok(db->append(event("行 4")));
  CHECK(plan!=planText(selection,displayed(),TextAction::down,false));
  ok(db->erase(b));
  CHECK(collectText(*plan,read).error==TextError::missing);
  CHECK(collectText(*up,read).value.empty());
  CHECK(!planText(selection,displayed(),TextAction::down,false));
  CHECK(std::get<std::string>(ok(db->read(hidden)).payload)=="別の履歴");
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  std::string suite = argv[1];
  auto dir = fs::current_path() / fs::path(u8"合成📎") / suite /
             std::to_string(Clock::now().time_since_epoch().count());
  CHECK(fs::create_directories(dir));
  int result = 0;
  try {
    if (suite == "scale")
      scale(path(dir));
    else if (suite == "text_batch")
      textBatchSuite(path(dir));
    else if (suite == "functional")
      functional(path(dir));
    else if (suite == "policy")
      policySuite(path(dir));
    else if (suite == "collection")
      collectionSuite(path(dir));
    else if (suite == "extras")
      extras(path(dir));
    else if (suite == "faults")
      faults(path(dir));
    else if (suite == "recovery")
      recovery(path(dir));
    else
      result = 2;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    result = 1;
  }
  fs::remove_all(dir);
  return result;
}
Image picture() { return {Encoding::dib_v5, 2, 1, {0, 1, 255, 0, 7}}; }
Files targets() {
  return {Operation::cut,
          {{"Z:\\合成\\a.zip", "a.zip", FileType::file, UINT64_MAX},
           {"\\\\synthetic\\共有", "共有", FileType::folder, {}},
           {"X:\\空", "空", FileType::file, 0}}};
}
void sql(sqlite3 *db, const char *query) {
  CHECK(sqlite3_exec(db, query, nullptr, nullptr, nullptr) == SQLITE_OK);
}
void functional(const std::string &dir) {
  CHECK(failed(open_store("."), Error::invalid));
  auto db = ok(open_store(dir));
  CHECK(ok(db->limits()).texts == 10000);
  std::string body =
      std::string(239, 'a') + "📎日本語%_\r\n" + std::string("a\0b", 3);
  Id a = ok(db->append(event(body))).id;
  Id b = ok(db->append(event(body))).id;
  CHECK(b > a);
  ok(db->pin(a, true));
  ok(db->reused(a, 900));
  auto rows = ok(db->list(Kind::text, {"語%_", b, 1, true}));
  CHECK(rows.size() == 1 && rows[0].id == a && rows[0].preview.size() == 239 &&
        rows[0].pinned);
  CHECK(ok(db->list(Kind::text, {"%x"})).empty());
  CHECK(failed(db->list(Kind::text, {"", 0, 201}), Error::invalid));
  CHECK(failed(db->append(event(std::string("\xed\xa0\x80"))), Error::invalid));
  auto file = ok(db->append(event(targets()))).id;
  auto invalid = targets();
  invalid.items.back().path.clear();
  CHECK(failed(db->append(event(invalid)), Error::invalid));
  CHECK(ok(db->usage()).files == 1);
  Id image = ok(db->append(event(picture()))).id;
  ok(db->pin(image, true));
  CHECK(ok(db->list(Kind::image, {"DIBV5"})).at(0).width == 2);
  Id sn = ok(db->save({0, "挨拶", "例", "初期"})).id;
  ok(db->save({sn, "分類", "更新", "本文"}));
  ok(db->configure({1, 0, 0, 9, 0}));
  CHECK(failed(db->read(b), Error::missing));
  CHECK(failed(db->append(event("超過")), Error::full));
  CHECK(failed(db->append(event(picture())), Error::full));
  db = ok(open_store(dir));
  auto t = ok(db->read(a));
  CHECK(t.utc_ms == 100 && t.source == "合成" && t.sequence == UINT32_MAX &&
        t.origin == Origin::edited && std::get<std::string>(t.payload) == body);
  CHECK(ok(db->limits()).image_bytes == 9);
  auto u = ok(db->usage());
  CHECK(u.images == 1 && u.image_bytes == 5 && u.disk_bytes > 0);
  auto f = std::get<Files>(ok(db->read(file)).payload);
  CHECK(f.operation == Operation::cut && f.items.size() == 3 &&
        f.items[0].size == UINT64_MAX && !f.items[1].size &&
        f.items[2].size == 0);
  CHECK(ok(db->list(Kind::files, {"共有"})).at(0).item_count == 3);
  ok(db->configure({0, 0, 0, 0, 1}));
  CHECK(failed(db->read(file), Error::missing));
  CHECK(ok(db->snippets({"分類", 0, 1, true})).at(0).text == "本文");
  ok(db->erase_snippet(sn));
  CHECK(failed(db->erase_snippet(sn), Error::missing));
  ok(db->pin(a, false));
  CHECK(failed(db->read(a), Error::missing));
  ok(db->configure({0, 0, 0, 5, 0}));
  ok(db->pin(image, false));
  auto derived = event(picture());
  derived.retain_source = image;
  CHECK(failed(db->append(derived), Error::full));
  CHECK(std::get<Image>(ok(db->read(image)).payload).bytes == picture().bytes);
  CHECK(ok(db->usage()).images == 1);
  Id next = ok(db->append(event(picture()))).id;
  CHECK(next > image && failed(db->read(image), Error::missing));
  CHECK(std::get<Image>(ok(db->read(next)).payload).bytes == picture().bytes);
  auto filename = dir + "/clipboard.db";
  sqlite3 *raw = nullptr;
  CHECK(sqlite3_open(filename.c_str(), &raw) == SQLITE_OK);
  sql(raw, "BEGIN IMMEDIATE");
  CHECK(failed(db->erase(next), Error::busy));
  sql(raw, "ROLLBACK");
  sql(raw, "CREATE TRIGGER inject BEFORE INSERT ON history BEGIN SELECT "
           "raise(ABORT,'fault'); END");
  CHECK(failed(db->append(event("rollback")), Error::corrupt));
  sql(raw, "DROP TRIGGER inject");
  ok(db->erase(next));
  CHECK(ok(db->usage()).images == 0);
  db.reset();
  sql(raw, "PRAGMA user_version=99");
  CHECK(sqlite3_close(raw) == SQLITE_OK);
  CHECK(failed(open_store(dir), Error::unsupported));
  auto bad = fs::path(std::u8string(dir.begin(), dir.end())) / "bad";
  fs::create_directory(bad);
  std::ofstream(bad / "clipboard.db", std::ios::binary) << "broken database";
  CHECK(failed(open_store(path(bad)), Error::corrupt));
  CHECK(fs::file_size(bad / "clipboard.db") == 15);
}
#ifdef __linux__
// Freeze inside SQLite before a large image can commit.
static int notify_fd = -1;
int before_commit(void *) {
  if (write(notify_fd, "!", 1) != 1)
    _exit(4);
  for (;;)
    pause();
}
int inject_hook(sqlite3 *db, char **, const sqlite3_api_routines *) {
  sqlite3_commit_hook(db, before_commit, nullptr);
  return SQLITE_OK;
}
void interrupted(const std::string &dir) {
  int fds[2];
  CHECK(pipe(fds) == 0);
  auto pid = fork();
  CHECK(pid >= 0);
  if (!pid) {
    close(fds[0]);
    notify_fd = fds[1];
    try {
      if (sqlite3_auto_extension(
              reinterpret_cast<void (*)(void)>(inject_hook)) != SQLITE_OK)
        _exit(5);
      auto db = ok(open_store(dir));
      auto im = dib(1);
      im.bytes.resize(4 * 1024 * 1024);
      db->append(event(std::move(im)));
    } catch (...) {
    }
    _exit(6);
  }
  close(fds[1]);
  char c;
  auto n = read(fds[0], &c, 1);
  close(fds[0]);
  int status;
  CHECK(kill(pid, SIGKILL) == 0 && waitpid(pid, &status, 0) == pid);
  CHECK(n == 1 && c == '!' && WIFSIGNALED(status) &&
        WTERMSIG(status) == SIGKILL);
  auto db = ok(open_store(dir));
  auto u = ok(db->usage());
  CHECK(u.images == 1 && u.texts == 101 && u.files == 1);
  CHECK(std::get<std::string>(ok(db->read(103)).payload) == "復旧");
}
#endif
void recovery(const std::string &dir) {
#ifdef __linux__
  int fds[2];
  CHECK(pipe(fds) == 0);
  auto pid = fork();
  CHECK(pid >= 0);
  if (pid == 0) {
    close(fds[0]);
    try {
      auto db = ok(open_store(dir));
      ok(db->save({0, "", "test", "定型文"}));
      ok(db->append(event(targets())));
      for (int i = 0; i < 100; ++i)
        ok(db->append(event(std::to_string(i))));
      Id ack = ok(db->append(event(picture()))).id;
      if (write(fds[1], &ack, sizeof ack) != sizeof ack)
        _exit(2);
      for (;;)
        pause();
    } catch (...) {
      _exit(3);
    }
  }
  close(fds[1]);
  Id ack = 0;
  auto received = read(fds[0], &ack, sizeof ack);
  close(fds[0]);
  int status;
  CHECK(kill(pid, SIGKILL) == 0 && waitpid(pid, &status, 0) == pid);
  CHECK(received == sizeof ack && ack == 102 && WIFSIGNALED(status) &&
        WTERMSIG(status) == SIGKILL);
  auto db = ok(open_store(dir));
  CHECK(std::get<Image>(ok(db->read(ack)).payload).bytes == picture().bytes);
  CHECK(std::get<Files>(ok(db->read(1)).payload).items[1].path ==
        targets().items[1].path);
  CHECK(ok(db->snippets({})).at(0).text == "定型文");
  for (int i = 0; i < 100; ++i)
    CHECK(std::get<std::string>(ok(db->read(i + 2)).payload) ==
          std::to_string(i));
  CHECK(ok(db->append(event("復旧"))).id > ack);
  db.reset();
  interrupted(dir);
#endif
}

void extras(const std::string &dir) {
  using namespace clipvionyx::detail;
  CapturePolicy policy{};
  CHECK(!policy.persist());
  policy.allowed = true;
  CHECK(policy.persist());
  policy.temporary = true;
  CHECK(!policy.persist());
  CHECK(ok(expand("{{名前}}さん{{名前}}", {{"名前", "{{例}}"}})) ==
        "{{例}}さん{{例}}");
  CHECK(failed(expand("{{未設定}}", {}), Error::missing));
  CHECK(lines("a\rb\r\nc\n", true) == "a\r\nb\r\nc\r\n");
  CHECK(hex(ok(parse_hex("#0afF01")), true) == "#0AFF01FF");
  CHECK(failed(parse_hex("#00000z"), Error::invalid));
  Raster r{2, 1, {{0, 0, 0, 0}, {255, 0, 0, 255}}};
  CHECK(ok(grayscale(r)) == Bytes({255, 76}));
  auto zoom = ok(resize(r, {1, 0, 1, 1}, 3, 2));
  CHECK(zoom.pixels.size() == 6 && zoom.pixels.back() == r.pixels[1]);
  CHECK(failed(resize(r, {UINT32_MAX, 0, 2, 1}, 1, 1), Error::invalid));
  std::vector<std::string> recognized{"日本語\r\n", "", "English"};
  CHECK(ok(ocr_text(recognized)) == "日本語\nEnglish");
  auto db = ok(open_store(dir));
  auto id = ok(db->append(event(picture()))).id;
  ok(db->append(event(targets())));
  ok(db->save({0, "", "test", "保全"}));
  ok(snapshot(dir, CopyMode::backup));
  ok(db->erase(id));
  CHECK(failed(snapshot(dir, CopyMode::backup), Error::denied));
  ok(snapshot(dir, CopyMode::restore));
  auto restored = ok(open_store(dir + "/restored"));
  CHECK(std::get<Image>(ok(restored->read(id)).payload).bytes ==
        picture().bytes);
  CHECK(ok(restored->usage()).files == 1 &&
        ok(restored->snippets({})).at(0).text == "保全");
  CHECK(failed(db->read(id), Error::missing));
}

int cap_pages(sqlite3 *db, char **, const sqlite3_api_routines *) {
  return sqlite3_exec(db, "PRAGMA max_page_count=64", nullptr, nullptr,
                      nullptr);
}
void faults(const std::string &dir) {
  auto db = ok(open_store(dir));
  auto id = ok(db->append(event("保存済み"))).id;
  db.reset();
  // Limit this test process's next connection, leaving the disk untouched.
  auto cap = reinterpret_cast<void (*)(void)>(cap_pages);
  CHECK(sqlite3_auto_extension(cap) == SQLITE_OK);
  db = ok(open_store(dir));
  sqlite3_cancel_auto_extension(cap);
  auto image = picture();
  image.bytes.resize(1024 * 1024);
  CHECK(failed(db->append(event(std::move(image))), Error::full));
  CHECK(ok(db->usage()).images == 0);
  CHECK(std::get<std::string>(ok(db->read(id)).payload) == "保存済み");
  ok(db->append(event("次")));
  db.reset();
  auto base = clipvionyx::detail::root(dir);
  fs::create_directory(base / "orphan");
  std::ofstream(base / "orphan" / "clipboard.db-wal") << "orphan";
  CHECK(failed(open_store(dir + "/orphan"), Error::corrupt));
  CHECK(!fs::exists(base / "orphan" / "clipboard.db"));
#ifdef __linux__
  if (geteuid() != 0) {
    auto file = base / "clipboard.db";
    auto prior = fs::status(file).permissions();
    fs::permissions(file, fs::perms::owner_read);
    CHECK(failed(open_store(dir), Error::denied));
    fs::permissions(file, prior);
  }
#endif
}

// Privacy boundaries, gesture identity, operation scheduling and paste receipt.
void policySuite(const std::string &dir) {
  using namespace clipvionyx::policy;
  CaptureSession session;
  CHECK(!session.observe(1));
  session.reset(Storage::ram, 1);
  CHECK(session.observe(2));
  auto busy = *session.pending();
  session.reset(Storage::history, 2);
  CHECK(!session.pending() && !session.observe(2));
  auto db = ok(open_store(dir));
  std::string marker = "synthetic-ram-only-71ec93";
  auto ingest = [&](Ticket request, unsigned read, const std::string &value) {
    auto route = session.finish(request, read);
    if (route == Storage::history)
      ok(db->append(event(value)));
    return route;
  };
  CHECK(ingest(busy, 2, marker) == Storage::stopped);
  CHECK(session.observe(3));
  auto stale = *session.pending();
  CHECK(session.observe(4));
  CHECK(ingest(stale, 3, marker) == Storage::stopped);
  CHECK(ingest(*session.pending(), 5, marker) == Storage::stopped);
  session.reset(Storage::ram, 6);
  CHECK(session.observe(7));
  CHECK(ingest(*session.pending(), 7, marker) == Storage::ram);
  CHECK(session.observe(8));
  auto paused = *session.pending();
  session.reset(Storage::stopped, 8);
  session.reset(Storage::history, 0);
  CHECK(!session.observe(8) && !session.observe(0));
  CHECK(ingest(paused, 8, marker) == Storage::stopped);
  CHECK(session.observe(9));
  CHECK(ingest(*session.pending(), 9, "persisted") == Storage::history);
  CHECK(ok(db->usage()).texts == 1);
  ok(detail::snapshot(dir, detail::CopyMode::backup));
  for (const auto &f : fs::recursive_directory_iterator(detail::root(dir))) {
    if (!f.is_regular_file())
      continue;
    std::ifstream input(f.path(), std::ios::binary);
    CHECK(input.good());
    std::string bytes{std::istreambuf_iterator<char>(input), {}};
    CHECK(bytes.find(marker) == std::string::npos);
  }

  Intent open{{Area::row, 0}, 0, 0, false, 72, 1};
  CHECK(open.matches(open));
  for (auto field : {0, 1, 2, 3, 4}) {
    auto now = open;
    if (field == 0) now.hit = {Area::button, 50};
    if (field == 1) now.tab = 1;
    if (field == 2) now.record = 71;
    if (field == 3) now.detail = true;
    if (field == 4) now.revision++;
    CHECK(!open.matches(now));
  }
  CHECK(queueShortcut(0, 0, false, false));
  CHECK(!queueShortcut(0, 1, false, false));
  CHECK(!queueShortcut(0, 0, true, false));
  CHECK(!queueShortcut(0, 0, false, true));
  for (int tab : {1, 2, 3}) CHECK(!queueShortcut(tab, 0, false, false));
  CHECK(!validPreview(2, 1) && !validPreview(0, 0) && validPreview(-5, -5));
  const std::string keys = "1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  for (int i = 0; i < 36; ++i) {
    CHECK(directKey(keys[i], false, false, 36) == i);
    CHECK(directKey(keys[i], false, true, 36) == -1);
    CHECK(directKey(keys[i], true, false, 36) == -1);
    CHECK(directKey(keys[i], false, false, i) == -1);
  }
  WorkLane<int> jobs;
  for (int i = 0; i < 8; ++i)
    CHECK(jobs.submit(i, false));
  for (int i = 10; i < 200; ++i)
    jobs.latest(i);
  CHECK(!jobs.submit(10, false));
  CHECK(jobs.submit(300, true) && jobs.take() == 300 && jobs.take() == 199);
  for (int i = 0; i < 8; ++i)
    CHECK(jobs.take() == i);
  CHECK(!jobs.ready());

  PasteQueue q;
  q.replace({L"A", L"B"});
  auto a = q.reserve();
  CHECK(!q.settle(a, false) && q.size() == 2 && q.reserve().value == L"A");
  CHECK(q.settle(a, true) && !q.settle(a, true) && q.reserve().value == L"B");
  auto b = q.reserve();
  q.replace({L"C"});
  CHECK(!q.settle(b, true) && q.reserve().value == L"C");
  CHECK(q.settle(q.reserve(), true) && q.empty());
}

// Simulate an external original store (no Windows codecs or real data).
struct FakePictures final : Pictures {
  bool held = false, blockFirstPage = false;
  std::map<std::string, std::vector<std::uint8_t>> originals;
  std::string put(const Image &im, Millis) override {
    auto key = std::to_string(im.bytes[40] + 256 * im.bytes[41]);
    originals[key] = im.bytes;
    return key;
  }
  std::vector<std::uint8_t> get(const std::string &key, Encoding) override {
    return originals.at(key);
  }
  bool drop(const std::string &key) override {
    if (blockFirstPage && key < "220")
      throw Failure{Error::busy};
    if (held)
      return false;
    originals.erase(key);
    return true;
  }
};
void collectionSuite(const std::string &base) {
  {
    FakePictures files;
    const auto dir=base+"/selected";
    CHECK(fs::create_directory(fs::path(std::u8string(dir.begin(),dir.end()))));
    auto db = ok(open_store(dir,&files));
    const auto a=ok(db->append(event(dib(4,1,1)))).id;
    const auto b=ok(db->append(event(dib(8,1,1)))).id;
    const auto text=ok(db->append(event("history"))).id;
    const auto meta=ok(db->append(event(Files{Operation::copy,{{"X:/demo","demo"}}}))).id;
    ok(db->pin(b,true));
    CHECK(failed(db->erase_page(Kind::image,{a,b}),Error::missing));
    CHECK(failed(db->erase_page(Kind::image,{a,text}),Error::missing));
    CHECK(failed(db->erase_page(Kind::image,{a,a}),Error::missing));
    CHECK(failed(db->erase_page(Kind::image,{}),Error::invalid));
    CHECK(failed(db->erase_page(Kind::image,std::vector<Id>(37,a)),Error::invalid));
    CHECK(ok(db->usage()).images==2 && files.originals.size()==2);
    ok(db->pin(b,false));
    files.held = true;
    ok(db->erase_page(Kind::image,{a,b}));
    CHECK(ok(db->usage()).images==0 && files.originals.size()==2);
    files.held = false;
    ok(db->erase_page(Kind::files,{meta}));
    CHECK(ok(db->usage()).files==0 && files.originals.empty());
    CHECK(ok(db->usage()).texts==1);
    ok(db->erase_page(Kind::text,{text}));
    CHECK(ok(db->usage()).texts==0);
  }
  {
    FakePictures files;
    auto dir = base + "/derive";
    CHECK(fs::create_directory(fs::path(std::u8string(dir.begin(),dir.end()))));
    auto db = ok(open_store(dir, &files));
    const auto original = dib(0, 1, 1), changed = dib(1, 1, 1);
    const auto image = ok(db->append(event(original))).id;
    auto edit = event(changed);
    edit.retain_source = image;
    ok(db->configure({0, 1, 0, 0, 0}));
    CHECK(failed(db->append(edit), Error::full));
    CHECK(files.originals.size() == 1 && ok(db->usage()).images == 1);
    CHECK(std::get<Image>(ok(db->read(image)).payload).bytes == original.bytes);
    ok(db->configure({}));
    const auto copy = ok(db->append(edit)).id;
    CHECK(copy != image && files.originals.size() == 2);
    CHECK(std::get<Image>(ok(db->read(copy)).payload).bytes == changed.bytes);
    CHECK(std::get<Image>(ok(db->read(image)).payload).bytes == original.bytes);
    db.reset();
    db = ok(open_store(dir, &files));
    CHECK(std::get<Image>(ok(db->read(image)).payload).bytes == original.bytes);
    CHECK(std::get<Image>(ok(db->read(copy)).payload).bytes == changed.bytes);
  }
  for (int n : {1, 128, 129, 256, 257, 1000}) {
    auto dir = base + "/" + std::to_string(n);
    CHECK(fs::create_directory(fs::path(std::u8string(dir.begin(), dir.end()))));
    FakePictures files;
    auto db = ok(open_store(dir, &files));
    for (int i = 0; i < n; ++i)
      ok(db->append(event(dib(i, 1, 1))));
    auto shared = ok(db->append(event(dib(0, 1, 1)))).id;
    ok(db->erase(shared));
    CHECK(int(files.originals.size()) == n);
    files.held = true;
    ok(db->clear_history());
    CHECK(int(files.originals.size()) == n);
    files.held = false;
    db.reset();
    files.blockFirstPage = n == 1000;
    db = ok(open_store(dir, &files));
    if (files.blockFirstPage) {
      const auto stalled = files.originals.size();
      CHECK(stalled == 1000);
      ok(db->append(event("rotate after locked rows")));
      CHECK(files.originals.size() < stalled);
      files.blockFirstPage = false;
    }
    auto conn = detail::connect(detail::root(dir) / "clipboard.db", SQLITE_OPEN_READONLY);
    for (const auto &[key, value] : files.originals)
      CHECK(detail::managed(conn.get(), key));
    CHECK(!detail::managed(conn.get(), "untracked"));
    CHECK(ok(db->usage()).images == 0);
    for (int i = 0; i < n / 128 + 3 && !files.originals.empty(); ++i)
      ok(db->append(event("cleanup tick")));
    CHECK(files.originals.empty());
  }
}
