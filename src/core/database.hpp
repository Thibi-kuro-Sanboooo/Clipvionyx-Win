#pragma once
#include <clipvionyx/core/store.hpp>
#include <filesystem>
#include <limits>
#include <sqlite3.h>
#include <string_view>

namespace clipvionyx::detail {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
using Number = std::uint64_t;

inline void require(bool ok, Error code = Error::invalid) {
  if (!ok)
    throw Failure{code};
}

inline void check(int rc) {
  Error error;
  switch (rc & 255) {
  case SQLITE_OK:
    return;
  case SQLITE_BUSY:
  case SQLITE_LOCKED:
    error = Error::busy;
    break;
  case SQLITE_READONLY:
  case SQLITE_PERM:
  case SQLITE_AUTH:
  case SQLITE_CANTOPEN:
    error = Error::denied;
    break;
  case SQLITE_FULL:
    error = Error::full;
    break;
  case SQLITE_NOTADB:
  case SQLITE_CORRUPT:
  case SQLITE_CONSTRAINT:
    error = Error::corrupt;
    break;
  case SQLITE_IOERR:
    error = Error::io;
    break;
  case SQLITE_TOOBIG:
    error = Error::invalid;
    break;
  default:
    error = Error::internal;
  }
  throw Failure{error, rc};
}

template <class F> auto guard(F f) noexcept -> Result<decltype(f())> {
  try {
    return f();
  } catch (Failure failure) {
    return failure;
  } catch (const fs::filesystem_error &) {
    return Failure{Error::io};
  } catch (...) {
    return Failure{Error::internal};
  }
}

// Validate scalar values without normalizing the original bytes.
inline void utf8(std::string_view s) {
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i++];
    if (c < 128)
      continue;
    require(c >= 0xc2 && c <= 0xf4);
    int n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    require(s.size() - i >= static_cast<size_t>(n));
    unsigned char next = s[i];
    require(!(c == 0xe0 && next < 0xa0) && !(c == 0xed && next >= 0xa0) &&
            !(c == 0xf0 && next < 0x90) && !(c == 0xf4 && next >= 0x90));
    while (n--)
      require((s[i++] & 0xc0) == 0x80);
  }
}
inline fs::path native_path(std::string_view dir) {
  utf8(dir);
  require(dir.find('\0') == std::string::npos);
  return fs::path(std::u8string(dir.begin(), dir.end()));
}
inline fs::path root(const std::string &dir) {
  fs::path p=native_path(dir);
  require(p.is_absolute() && fs::is_directory(p));
  return p;
}
using Connection = std::unique_ptr<sqlite3, decltype(&sqlite3_close_v2)>;
inline Connection connect(const fs::path &path, int flags) {
  for (auto suffix : {"", "-wal", "-shm", "-journal"}) {
    auto file = path;
    file += suffix;
    require(!fs::is_symlink(file), Error::denied);
    if (*suffix && (flags & SQLITE_OPEN_CREATE))
      require(!fs::exists(file), Error::corrupt);
  }
  auto name = path.u8string();
  sqlite3 *raw = nullptr;
  int rc = sqlite3_open_v2(reinterpret_cast<const char *>(name.c_str()), &raw,
                           flags | SQLITE_OPEN_NOFOLLOW | SQLITE_OPEN_EXRESCODE,
                           nullptr);
  Connection db(raw, sqlite3_close_v2);
  check(rc);
  check(sqlite3_busy_timeout(raw, 150));
  check(sqlite3_db_config(raw, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr));
  check(sqlite3_db_config(raw, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr));
  return db;
}
inline void exec(sqlite3 *db, const char *sql) {
  check(sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}
class Statement {
  std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt{
      nullptr, sqlite3_finalize};
  void bind(int i, Id n) { check(sqlite3_bind_int64(stmt.get(), i, n)); }
  void bind(int i, const std::string &s) {
    check(sqlite3_bind_text64(stmt.get(), i, s.data(), s.size(),
                              SQLITE_TRANSIENT, SQLITE_UTF8));
  }
  // Only intern() binds a BLOB. Its input event outlives both statements.
  void bind(int i, const Bytes &b) {
    check(
        sqlite3_bind_blob64(stmt.get(), i, b.data(), b.size(), SQLITE_STATIC));
  }

public:
  template <class... Args>
  Statement(sqlite3 *db, const char *sql, const Args &...args) {
    sqlite3_stmt *raw = nullptr;
    check(sqlite3_prepare_v2(db, sql, -1, &raw, nullptr));
    stmt.reset(raw);
    int i = 0;
    (bind(++i, args), ...);
  }
  bool next() {
    int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW)
      return true;
    if (rc != SQLITE_DONE)
      check(rc);
    return false;
  }
  void expect(Error code = Error::corrupt) { require(next(), code); }
  Id num(int i = 0) { return sqlite3_column_int64(stmt.get(), i); }
  std::uint32_t unsigned32(int i) {
    auto v = num(i);
    require(v >= 0 && v <= UINT32_MAX, Error::corrupt);
    return static_cast<std::uint32_t>(v);
  }
  std::string str(int i = 0) {
    auto p = sqlite3_column_text(stmt.get(), i);
    require(p, Error::corrupt);
    return {reinterpret_cast<const char *>(p),
            static_cast<size_t>(sqlite3_column_bytes(stmt.get(), i))};
  }
  Bytes blob(int i) {
    auto p =
        static_cast<const std::uint8_t *>(sqlite3_column_blob(stmt.get(), i));
    require(p, Error::corrupt);
    return {p, p + sqlite3_column_bytes(stmt.get(), i)};
  }
};
template <class... Args>
Id scalar(sqlite3 *db, const char *sql, const Args &...args) {
  Statement s(db, sql, args...);
  s.expect();
  return s.num();
}
template <class... Args>
void run(sqlite3 *db, const char *sql, const Args &...args) {
  Statement(db, sql, args...).next();
}
template <class F> auto transact(sqlite3 *db, F f) {
  exec(db, "BEGIN IMMEDIATE");
  try {
    auto result = f();
    exec(db, "COMMIT");
    return result;
  } catch (...) {
    if (!sqlite3_get_autocommit(db))
      sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    throw;
  }
}
} // namespace clipvionyx::detail
