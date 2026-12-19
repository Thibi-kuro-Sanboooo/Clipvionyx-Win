#pragma once
#include "schema.hpp"
namespace clipvionyx::detail {
inline Bytes read_asset(sqlite3 *db, Pictures &files, Id id, Encoding fmt) {
  Statement s(db, "SELECT file FROM assets WHERE event=?", id);
  s.expect();
  return files.get(s.str(), fmt);
}
// Both live references and pending deletions own the original. Neither
// belongs in the orphan recovery area, even if a previous drop was blocked.
inline bool managed(sqlite3 *db, const std::string &key) {
  return scalar(db, "SELECT EXISTS(SELECT 1 FROM assets WHERE file=?1) OR "
                    "EXISTS(SELECT 1 FROM garbage WHERE file=?1)", key) != 0;
}
inline void collect(sqlite3 *db, Pictures &files, std::string &cursor) noexcept {
  try {
    if (!scalar(db, "SELECT EXISTS(SELECT 1 FROM garbage)")) {
      cursor.clear();
      return;
    }
    // Rotate through blocked originals. Do not starve keys after a locked page.
    if (!cursor.empty() && !scalar(db,
          "SELECT EXISTS(SELECT 1 FROM garbage WHERE file>?)", cursor))
      cursor.clear();
    std::vector<std::string> done;
    {
      Statement q(db, "SELECT file FROM garbage WHERE file>? ORDER BY file LIMIT 128", cursor);
      while (q.next()) {
        auto file = q.str();
        cursor = file;
        bool retired = scalar(db, "SELECT EXISTS(SELECT 1 FROM assets WHERE file=?)", file);
        if (!retired) {
          try { retired = files.drop(file); }
          catch (...) { continue; } // retry only this original later
        }
        if (retired)
          done.push_back(file);
      }
    }
    if (!done.empty())
      transact(db, [&] {
        for (auto &file : done)
          run(db, "DELETE FROM garbage WHERE file=?", file);
        return 0;
      });
  } catch (...) { /* retry after next commit */
  }
}
inline void copy_db(sqlite3 *db, const fs::path &target) {
  require(!fs::exists(target), Error::denied);
  auto dest = connect(target, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
  exec(dest.get(), "PRAGMA synchronous=FULL");
  auto b = sqlite3_backup_init(dest.get(), "main", db, "main");
  require(b != nullptr, Error::io);
  auto rc = sqlite3_backup_step(b, -1);
  check(sqlite3_backup_finish(b));
  require(rc == SQLITE_DONE, Error::io);
  verify(dest.get());verifySources(dest.get());
  {
    Statement q(dest.get(), "PRAGMA integrity_check");
    q.expect();
    require(q.str() == "ok", Error::corrupt);
  }
  exec(dest.get(), "PRAGMA wal_checkpoint(TRUNCATE)");
}
inline void upgrade(sqlite3 *db, const fs::path &path, Pictures &files) {
  if (scalar(db, "PRAGMA user_version") == 1) {
    if (scalar(db, "SELECT count(*) FROM history WHERE kind=1")) {
      auto backup = path.parent_path() / "before-v2.db";
      for (int i = 1; fs::exists(backup); ++i)
        backup =
            path.parent_path() / ("before-v2-" + std::to_string(i) + ".db");
      copy_db(db, backup);
    }
    transact(db, [&] {
      exec(
          db,
          R"(CREATE TABLE assets(event INTEGER PRIMARY KEY REFERENCES history ON DELETE CASCADE,file TEXT NOT NULL) STRICT;
   CREATE INDEX byfile ON assets(file);
   CREATE TABLE garbage(file TEXT PRIMARY KEY) STRICT;
   CREATE TRIGGER discarded AFTER DELETE ON assets BEGIN INSERT OR IGNORE INTO garbage VALUES(old.file); END;)");
      {
        Statement q(
            db, "SELECT h.id,h.stamp,h.format,h.width,h.height,c.pixels FROM "
                "history h JOIN content c ON c.id=h.payload WHERE h.kind=1");
        while (q.next()) {
          Image im{Encoding(q.num(2)), q.unsigned32(3), q.unsigned32(4), q.blob(5)};
          auto file = files.put(im, q.num(1));
          require(files.get(file, im.format) == im.bytes, Error::io);
          run(db, "INSERT INTO assets VALUES(?,?)", q.num(), file);
        }
      }
      require(scalar(db, "SELECT count(*) FROM history WHERE kind=1") ==
                  scalar(db, "SELECT count(*) FROM assets"),
              Error::corrupt);
      exec(db, "UPDATE history SET payload=NULL WHERE kind=1;DELETE FROM "
               "content WHERE pixels IS NOT NULL;PRAGMA user_version=2");
      return 0;
    });
  }
  require(!scalar(db, "SELECT EXISTS(SELECT 1 FROM history h LEFT JOIN assets "
                      "a ON a.event=h.id WHERE h.kind=1 AND a.event IS NULL)"),
          Error::corrupt);
}
} // namespace clipvionyx::detail
