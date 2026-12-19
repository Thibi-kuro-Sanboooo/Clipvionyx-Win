#pragma once
#include "database.hpp"

namespace clipvionyx::detail {
constexpr int application = 0x43565058;
constexpr auto schema = R"sql(
PRAGMA application_id=0x43565058;
PRAGMA user_version=1;
CREATE TABLE settings(id INTEGER PRIMARY KEY CHECK(id=1), texts INTEGER, images INTEGER,
 files INTEGER, bytes INTEGER, days INTEGER) STRICT;
INSERT INTO settings VALUES(1,10000,5000,10000,2500000000,0);
CREATE TABLE content(id INTEGER PRIMARY KEY, hash INTEGER NOT NULL, body TEXT, pixels BLOB,
 CHECK((body IS NULL) != (pixels IS NULL))) STRICT;
CREATE INDEX lookup ON content(hash);
CREATE TABLE history(id INTEGER PRIMARY KEY AUTOINCREMENT, kind INTEGER NOT NULL,
 stamp INTEGER, seq INTEGER, source TEXT, origin INTEGER, pinned INTEGER DEFAULT 0,
 reused INTEGER, payload INTEGER REFERENCES content, preview TEXT,
 format INTEGER, width INTEGER, height INTEGER, operation INTEGER, items INTEGER, bytes INTEGER) STRICT;
CREATE INDEX timeline ON history(kind,id);
CREATE INDEX oldest ON history(kind,pinned,id);
CREATE INDEX expiry ON history(stamp) WHERE pinned=0;
CREATE INDEX refs ON history(payload);
CREATE TABLE metadata(event INTEGER REFERENCES history ON DELETE CASCADE,
 pos INTEGER, path TEXT, name TEXT, type INTEGER, size TEXT,
 PRIMARY KEY(event,pos)) STRICT, WITHOUT ROWID;
CREATE TABLE snippets(id INTEGER PRIMARY KEY AUTOINCREMENT, category TEXT, name TEXT, body TEXT) STRICT;
CREATE TABLE totals(kind INTEGER PRIMARY KEY, n INTEGER, bytes INTEGER) STRICT;
INSERT INTO totals VALUES(0,0,0),(1,0,0),(2,0,0);
CREATE TRIGGER added AFTER INSERT ON history BEGIN
 UPDATE totals SET n=n+1,bytes=bytes+new.bytes WHERE kind=new.kind;
END;
CREATE TRIGGER removed AFTER DELETE ON history BEGIN
 UPDATE totals SET n=n-1,bytes=bytes-old.bytes WHERE kind=old.kind;
 DELETE FROM content WHERE id=old.payload AND NOT EXISTS(SELECT 1 FROM history WHERE payload=old.payload);
END;
)sql";
inline void verify(sqlite3 *db) {
  require(scalar(db, "PRAGMA application_id") == application &&
              (scalar(db, "PRAGMA user_version") == 1 ||
               scalar(db, "PRAGMA user_version") == 2),
          Error::unsupported);
  require(scalar(db, "SELECT count(*) FROM sqlite_schema WHERE name IN "
                     "('settings','content','history','metadata','snippets','"
                     "totals','added','removed')") == 8,
          Error::corrupt);
}
// Integrity check for accidental damage, not authentication.
inline Id sourceHash(const Bytes& b){uint64_t h=14695981039346656037ULL;for(auto x:b)h=(h^x)*1099511628211ULL;return static_cast<Id>(h);}
inline Original checkedSource(Statement& q){auto e=q.str();auto n=q.unsigned32(1);
 require(clipboard_name(e)&&n>0&&n<=256&&q.num(2)>0&&q.num(2)<=16*1024*1024,Error::corrupt);
 auto b=q.blob(3);require(sourceHash(b)==q.num(4),Error::corrupt);return {std::move(e),n,std::move(b)};}
inline void verifySources(sqlite3* db){require(!Statement(db,"PRAGMA foreign_key_check").next(),Error::corrupt);
 if(!scalar(db,"SELECT count(*) FROM sqlite_schema WHERE name='imported_originals'"))return;
 Statement q(db,"SELECT ext,frames,length(raw),raw,checksum,kind,origin FROM imported_originals JOIN history ON event=history.id");
 while(q.next()){require(q.num(5)==int(Kind::image)&&q.num(6)==int(Origin::drop),Error::corrupt);checkedSource(q);}}
inline Connection initialize(const fs::path &path) {
  bool fresh = !fs::exists(path);
  if (!fresh)
    require(fs::is_regular_file(path) && fs::file_size(path) > 0,
            Error::corrupt);
  auto conn =
      connect(path, SQLITE_OPEN_READWRITE | (fresh ? SQLITE_OPEN_CREATE : 0));
  auto db = conn.get();
  require(!sqlite3_db_readonly(db, "main"), Error::denied);
  if (!fresh)
    verify(db);
  {
    Statement wal(db, "PRAGMA journal_mode=WAL");
    wal.expect();
    require(wal.str() == "wal", Error::unsupported);
  }
  exec(db, "PRAGMA synchronous=FULL; PRAGMA foreign_keys=ON; PRAGMA "
           "secure_delete=ON; PRAGMA temp_store=MEMORY");
  require(scalar(db, "PRAGMA synchronous") == 2 &&
              scalar(db, "PRAGMA foreign_keys") == 1,
          Error::unsupported);
  if (fresh)
    transact(db, [&] {
      require(!scalar(db, "SELECT count(*) FROM sqlite_schema"),
              Error::unsupported);
      exec(db, schema);
      verify(db);
      return 0;
    });
  return conn;
}
} // namespace clipvionyx::detail
