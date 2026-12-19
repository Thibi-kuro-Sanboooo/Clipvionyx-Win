#pragma once
#include "schema.hpp"

namespace clipvionyx::detail {
// Both backup and restore stage a separate, verified store. The host must
// explicitly select it. Never overwrite the active database or an older copy.
enum class CopyMode { backup, restore };
inline Ack snapshot(const std::string &directory, CopyMode mode) {
  return guard([&] {
    auto base = root(directory);
    auto backup = base / "backup";
    auto source = mode == CopyMode::backup ? base : backup;
    auto target = mode == CopyMode::backup ? backup : base / "restored";
    require(!fs::is_symlink(source), Error::denied);
    auto src = connect(source / "clipboard.db", SQLITE_OPEN_READONLY);
    verify(src.get());
    require(scalar(src.get(),"PRAGMA user_version")==1,Error::unsupported); // v2 also needs its external images
    require(fs::create_directory(target), Error::denied);
    auto stage = target / "pending.db";
    auto dst = connect(stage, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    exec(dst.get(), "PRAGMA synchronous=FULL");
    auto handle = sqlite3_backup_init(dst.get(), "main", src.get(), "main");
    if (!handle)
      throw Failure{Error::io, sqlite3_extended_errcode(dst.get())};
    int rc = sqlite3_backup_step(handle, -1);
    check(sqlite3_backup_finish(handle));
    require(rc == SQLITE_DONE, Error::io);
    verify(dst.get());verifySources(dst.get());
    {
      Statement integrity(dst.get(), "PRAGMA integrity_check");
      integrity.expect();
      require(integrity.str() == "ok" &&
                  !Statement(dst.get(), "PRAGMA foreign_key_check").next(),
              Error::corrupt);
    }
    exec(dst.get(), "PRAGMA wal_checkpoint(TRUNCATE)");
    dst.reset();
    fs::rename(stage, target / "clipboard.db");
    return Committed{0};
  });
}
} // namespace clipvionyx::detail
