#include "schema.hpp"
#include "search_sql.hpp"
#include "assets.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>

namespace clipvionyx {
namespace {
using namespace detail;
constexpr std::array formats{"PNG", "DIBV5", "DIB"};
void validate(const Query &q) {
  utf8(q.contains);
  require(q.before >= 0 && q.limit && q.limit <= 200);
}
std::string preview(const std::string &s) {
  size_t n = std::min<size_t>(s.size(), 240);
  while (n < s.size() && (s[n] & 0xc0) == 0x80)
    --n;
  return s.substr(0, n);
}

// Hash is only a lookup hint. A collision never authorizes reuse.
template <class T> Id intern(sqlite3 *db, const T &data) {
  Number hash = 14695981039346656037ULL;
  for (unsigned char byte : data)
    hash = (hash ^ byte) * 1099511628211ULL;
  auto key = static_cast<Id>(hash);
  constexpr bool text = std::is_same_v<T, std::string>;
  Statement find(db,
                 text ? "SELECT id FROM content WHERE hash=? AND body=?"
                      : "SELECT id FROM content WHERE hash=? AND pixels=?",
                 key, data);
  if (find.next())
    return find.num();
  run(db,
      text ? "INSERT INTO content(hash,body) VALUES(?,?)"
           : "INSERT INTO content(hash,pixels) VALUES(?,?)",
      key, data);
  return sqlite3_last_insert_rowid(db);
}
Limits settings(sqlite3 *db) {
  Statement s(db,
              "SELECT texts,images,files,bytes,days FROM settings WHERE id=1");
  s.expect();
  auto get = [&](int i) {
    require(s.num(i) >= 0, Error::corrupt);
    return Number(s.num(i));
  };
  return {get(0), get(1), get(2), get(3), get(4)};
}
void trim(sqlite3 *db, Limits l, int only = -1) {
  if (l.age_days && l.age_days <= INT64_MAX / 86400000) {
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count();
    run(db, "DELETE FROM history WHERE pinned=0 AND stamp<?",
        now - static_cast<Id>(l.age_days) * 86400000);
  }
  std::array counts{l.texts, l.images, l.files};
  for (int k = 0; k < 3; ++k) {
    if (only >= 0 && k != only)
      continue;
    if (counts[k])
      run(db, R"(DELETE FROM history WHERE id IN (
 SELECT id FROM history WHERE kind=?1 AND pinned=0 ORDER BY id
 LIMIT (SELECT max(0,n-?2) FROM totals WHERE kind=?1)))",
          k, counts[k]);
    if (k == 1 && l.image_bytes) {
      Id excess = scalar(db, "SELECT bytes FROM totals WHERE kind=1") -
                  static_cast<Id>(l.image_bytes);
      if (excess > 0) {
        Id last = 0;
        {
          Statement s(db, "SELECT id,bytes FROM history WHERE kind=1 AND "
                          "pinned=0 ORDER BY id");
          while (excess > 0 && s.next()) {
            last = s.num();
            excess -= s.num(1);
          }
        }
        run(db, "DELETE FROM history WHERE kind=1 AND pinned=0 AND id<=?",
            last);
      }
    }
  }
}
class Database final : public Store {
  fs::path path;
  Pictures *pictures;
  std::string gcCursor;
  Connection conn;
  sqlite3 *db;
  template <class F> Ack write(F f) {
    auto result =
        guard([&] { return transact(db, [&] { return Committed{f()}; }); });
    if (result.index() && pictures)
      collect(db, *pictures, gcCursor);
    return result;
  }
  void changed(Id id) {
    require(id > 0);
    require(sqlite3_changes(db) == 1, Error::missing);
  }

public:
  explicit Database(fs::path p, Pictures *adapter)
      : path(std::move(p)), pictures(adapter), conn(initialize(path)),
        db(conn.get()) {
    registerSearch(db);
    exec(db,"CREATE TABLE IF NOT EXISTS snippet_positions(event INTEGER PRIMARY KEY REFERENCES snippets ON DELETE CASCADE,pos INTEGER NOT NULL) STRICT");
    exec(db,"CREATE TABLE IF NOT EXISTS imported_originals(event INTEGER PRIMARY KEY REFERENCES history ON DELETE CASCADE,ext TEXT NOT NULL,frames INTEGER NOT NULL,raw BLOB NOT NULL,checksum INTEGER NOT NULL) STRICT");
    if (pictures)
      upgrade(db, path, *pictures);
    else
      require(scalar(db, "PRAGMA user_version") == 1, Error::unsupported);
    auto l = settings(db);
    if (l.age_days)
      transact(db, [&] {
        trim(db, l);
        return 0;
      });
    if (pictures)
      collect(db, *pictures, gcCursor);
  }
  Result<calendar::Counts> counts(Kind kind,calendar::Month month) override {
    return guard([&]{
      calendar::MonthRange r(month);
      require(!r.days.empty() && int(kind)>=0 && int(kind)<=2);
      // Read only timestamps. Existing indexes cover the month's unpinned rows
      // and the selected kind's pinned subset. No migration, idle scan or cache.
      Statement q(db,"SELECT stamp FROM history INDEXED BY expiry WHERE pinned=0 AND kind=?1 AND stamp>=?2 AND stamp<?3 "
                     "UNION ALL SELECT stamp FROM history INDEXED BY oldest WHERE kind=?1 AND pinned=1 AND stamp>=?2 AND stamp<?3",
                     int(kind),r.days.front().start,r.days.back().end);
      calendar::Counts c{};while(q.next())r.add(c,q.num());return c;
    });
  }
  Result<std::string> picture(Id id) override {
    return guard([&] {
      require(pictures != nullptr, Error::unsupported);
      Statement q(db, "SELECT file FROM assets WHERE event=?", id);
      q.expect(Error::missing);
      return q.str();
    });
  }
  Ack annotate(Id id, const std::string &text) override {
    return write([&] {
      utf8(text);
      run(db, "UPDATE history SET preview=? WHERE id=? AND kind=1", text, id);
      changed(id);
      return id;
    });
  }
  Ack annotateCaptured(Id id, const std::string &text) override {
    return write([&] {
      utf8(text);
      require(id > 0 && !text.empty() && text.size() <= 65536 &&
              text.find('\0') == text.npos);
      run(db, R"(UPDATE history SET preview=? WHERE id=? AND kind=1 AND origin=0
        AND seq<>0 AND source<>'' AND preview=CASE format
        WHEN 0 THEN 'PNG' WHEN 1 THEN 'DIBV5' WHEN 2 THEN 'DIB' END)", text, id);
      changed(id);
      return id;
    });
  }
  Ack append(const Event &e) override {
    if(e.origin == Origin::drop && (e.sequence != 0 || e.retain_source != 0 || e.payload.index() == 0))
      return Failure{Error::invalid}; // Reject before any Pictures staging.
    if(auto im=std::get_if<Image>(&e.payload);im&&im->original){
      const auto& o=*im->original;if(e.origin!=Origin::drop||!clipboard_name(o.ext)||!o.frames||o.frames>256||o.bytes.empty()||o.bytes.size()>16u*1024*1024)return Failure{Error::invalid};
    }
    std::string key;
    // Derived saves may be rejected by the source-retention check. In
    // that path do not stage a new image on disk before checking capacity.
    if (pictures && !e.retain_source)
      if (auto image = std::get_if<Image>(&e.payload)) {
        auto stage = guard([&] {
          auto l = settings(db);
          require(!l.image_bytes || (uint64_t(image->bytes.size())+(image->original?image->original->bytes.size():0))<=l.image_bytes,
                  Error::full);
          return pictures->put(*image, e.utc_ms);
        });
        if (auto err = std::get_if<Failure>(&stage))
          return *err;
        key = std::get<std::string>(stage);
      }
    return write([&] {
      utf8(e.source);
      require(e.origin == Origin::clipboard || e.origin == Origin::edited ||
              e.origin == Origin::drop);
      const auto limits = settings(db);
      int kind = static_cast<int>(e.payload.index());
      std::string label;
      Id content = 0, bytes = 0;
      unsigned w = 0, h = 0, count = 0;
      int format = 0, operation = 0;
      auto files = std::get_if<Files>(&e.payload);
      if (auto t = std::get_if<std::string>(&e.payload)) {
        utf8(*t);
        label = preview(*t);
        content = intern(db, *t);
      } else if (auto img = std::get_if<Image>(&e.payload)) {
        format = static_cast<int>(img->format);
        w = img->width;
        h = img->height;
        require(format >= 0 && format < 3 && w && h && !img->bytes.empty());
        require(!limits.image_bytes || img->bytes.size() <= limits.image_bytes,
                Error::full);
        label = formats[format];
        bytes = static_cast<Id>(img->bytes.size());
        if(img->original){bytes+=img->original->bytes.size();require(!limits.image_bytes||uint64_t(bytes)<=limits.image_bytes,Error::full);
          label=img->original->ext+" / "+std::to_string(img->original->frames)+" 面（原形式保存）";}
        if (!pictures)
          content = intern(db, img->bytes);
      } else {
        require(files && !files->items.empty() &&
                files->items.size() <= UINT32_MAX);
        operation = static_cast<int>(files->operation);
        require(operation >= 0 && operation <= 2);
        count = static_cast<unsigned>(files->items.size());
        auto &first = files->items.front();
        label = preview(first.name.empty() ? first.path : first.name);
      }
      run(db,
          R"(INSERT INTO history(kind,stamp,seq,source,origin,payload,preview,format,width,height,operation,items,bytes)
 VALUES(?,?,?,?,?,nullif(?,0),?,?,?,?,?,?,?))",
          kind, e.utc_ms, e.sequence, e.source, int(e.origin), content, label,
          format, w, h, operation, count, bytes);
      Id id = sqlite3_last_insert_rowid(db);
      if(auto im=std::get_if<Image>(&e.payload);im&&im->original){const auto& o=*im->original;
        run(db,"INSERT INTO imported_originals VALUES(?,?,?,?,?)",id,o.ext,o.frames,o.bytes,sourceHash(o.bytes));}
      if (!key.empty())
        run(db, "INSERT INTO assets VALUES(?,?)", id, key);
      if (files) {
        Id pos = 0;
        for (auto &item : files->items) {
          utf8(item.path);
          utf8(item.name);
          require(!item.path.empty() &&
                  item.path.find('\0') == std::string::npos &&
                  int(item.type) >= 0 && int(item.type) <= 2);
          run(db, "INSERT INTO metadata VALUES(?,?,?,?,?,?)", id, pos++,
              item.path, item.name, int(item.type),
              item.size ? std::to_string(*item.size) : std::string{});
        }
      }
      trim(db, limits, kind);
      if (e.retain_source != 0) {
        require(kind == 1 && e.origin == Origin::edited && e.retain_source > 0 &&
                e.retain_source != id);
        require(scalar(db, "SELECT EXISTS(SELECT 1 FROM history WHERE id=? AND kind=1)",
                       e.retain_source), Error::full);
      }
      require(scalar(db, "SELECT EXISTS(SELECT 1 FROM history WHERE id=?)", id),
              Error::full);
      if (pictures && e.retain_source) {
        // In the rare event of interruption between the file and SQL
        // commits, startup recovery retains the unreferenced original.
        auto retained = pictures->put(std::get<Image>(e.payload), e.utc_ms);
        require(!retained.empty(), Error::io);
        run(db, "INSERT INTO assets VALUES(?,?)", id, retained);
      }
      return id;
    });
  }
  Result<Event> read(Id id) override {
    return guard([&] {
      require(id > 0);
      Statement s(
          db,
          R"(SELECT stamp,seq,source,origin,kind,body,format,width,height,pixels,operation,items
 FROM history h LEFT JOIN content c ON c.id=h.payload WHERE h.id=?)",
          id);
      s.expect(Error::missing);
      Event e{s.num(), s.unsigned32(1), s.str(2), Origin(s.num(3)), {}};
      switch (s.num(4)) {
      case 0:
        e.payload = s.str(5);
        break;
      case 1:
        e.payload =
            Image{Encoding(s.num(6)), s.unsigned32(7), s.unsigned32(8),
                  pictures ? read_asset(db, *pictures, id, Encoding(s.num(6)))
                           : s.blob(9)};
        {Statement q(db,"SELECT ext,frames,length(raw),raw,checksum FROM imported_originals WHERE event=?",id);
        if(q.next())std::get<Image>(e.payload).original=std::make_shared<Original>(checkedSource(q));}
        break;
      case 2: {
        Files f{Operation(s.num(10)), {}};
        Statement m(db,
                    "SELECT path,name,type,size FROM metadata WHERE event=? "
                    "ORDER BY pos",
                    id);
        while (m.next()) {
          Item item{m.str(), m.str(1), FileType(m.num(2)), {}};
          auto size = m.str(3);
          if (!size.empty()) {
            Number value;
            auto end = size.data() + size.size();
            auto result = std::from_chars(size.data(), end, value);
            require(result.ec == std::errc{} && result.ptr == end,
                    Error::corrupt);
            item.size = value;
          }
          f.items.push_back(std::move(item));
        }
        require(f.items.size() == s.unsigned32(11), Error::corrupt);
        e.payload = std::move(f);
        break;
      }
      default:
        throw Failure{Error::corrupt};
      }
      return e;
    });
  }
  Result<std::vector<Row>> list(Kind k, const Query &q) override {
    return guard([&] {
      validate(q);
      require(int(k) >= 0 && int(k) <= 2);
      std::string sql =
          R"(SELECT id,stamp,source,preview,pinned,width,height,items,operation
 FROM history h WHERE kind=?1 AND id<=?2 )";
      if (q.pinned_only)
        sql += "AND pinned=1 ";
      if (!q.source.empty())
        sql += q.strict_search ? "AND instr(source,?5) " : "AND clip_match(source,?5) ";
      if (q.since)
        sql += "AND stamp>=?6 ";
      if (q.min_chars && k == Kind::text)
        sql += "AND length((SELECT body FROM content WHERE id=h.payload))>=?7 ";
      sql += "AND (?5 IS NOT NULL AND ?6 IS NOT NULL AND ?7 IS NOT NULL) ";
      sql += q.until ? "AND stamp<?8 " : "AND ?8 IS NOT NULL ";
      sql += q.strict_search ? R"(AND (?3='' OR instr(source,?3) OR CASE kind
 WHEN 0 THEN instr((SELECT body FROM content WHERE id=h.payload),?3)
 WHEN 1 THEN instr(preview,?3)
 WHEN 2 THEN EXISTS(SELECT 1 FROM metadata WHERE event=h.id AND (instr(path,?3) OR instr(name,?3))) END)
 )" : R"(AND (?3='' OR clip_match(source,?3) OR CASE kind
 WHEN 0 THEN clip_match((SELECT body FROM content WHERE id=h.payload),?3)
 WHEN 1 THEN clip_ocr(preview,?3)
 WHEN 2 THEN EXISTS(SELECT 1 FROM metadata WHERE event=h.id AND (clip_match(path,?3) OR clip_match(name,?3))) END) )";
      sql += " ORDER BY id DESC LIMIT ?4";
      Statement s(db, sql.c_str(), int(k), q.before ? q.before - 1 : INT64_MAX,
                  q.contains, q.limit, q.source, q.since, q.min_chars,q.until);
      std::vector<Row> rows;
      while (s.next())
        rows.push_back({s.num(), s.num(1), s.str(2), s.str(3), bool(s.num(4)),
                        s.unsigned32(5), s.unsigned32(6), s.unsigned32(7),
                        Operation(s.num(8))});
      return rows;
    });
  }
  Ack pin(Id id, bool value) override {
    return write([&] {
      run(db, "UPDATE history SET pinned=? WHERE id=?", value, id);
      changed(id);
      if (!value)
        trim(db, settings(db));
      return id;
    });
  }
  Ack clear_history() override {
    return write([&] {
      run(db, "DELETE FROM history");
      return 0;
    });
  }
  Ack erase_page(Kind kind, const std::vector<Id> &ids) override {
    return write([&] {
      require(!ids.empty() && ids.size() <= 36);
      for (auto id : ids) {
        run(db, "DELETE FROM history WHERE id=? AND kind=? AND pinned=0", id, int(kind));
        changed(id); // missing/duplicate/changed/pinned: rollback the whole set
      }
      return Id(ids.size());
    });
  }
  Ack erase(Id id) override {
    return write([&] {
      run(db, "DELETE FROM history WHERE id=?", id);
      changed(id);
      return id;
    });
  }
  Ack reused(Id id, Millis time) override {
    return write([&] {
      run(db, "UPDATE history SET reused=? WHERE id=?", time, id);
      changed(id);
      return id;
    });
  }
  Result<std::vector<Snippet>> snippets(const Query &q) override {
    return guard([&] {
      validate(q);
      std::string sql = "SELECT id,category,name,body FROM snippets WHERE (?5=0 OR category=?6) AND id<=?1 AND ";
      sql += q.strict_search ? "(?2='' OR instr(category,?2) OR instr(name,?2) OR instr(body,?2)) ORDER BY "
                             : "(?2='' OR clip_match(category,?2) OR clip_match(name,?2) OR clip_match(body,?2)) ORDER BY ";
      if (q.snippet_order == 1)
        sql += "name COLLATE NOCASE,";
      if (q.snippet_order == 2)
        sql += "category COLLATE NOCASE,name COLLATE NOCASE,";
      if(q.snippet_order==3)sql+="category COLLATE BINARY,COALESCE((SELECT pos FROM snippet_positions WHERE event=snippets.id),-id),";
      sql += "id DESC LIMIT ?3 OFFSET ?4";
      Statement s(db, sql.c_str(), q.before ? q.before - 1 : INT64_MAX,
                  q.contains, q.limit, q.offset, Id(q.snippet_group.has_value()),q.snippet_group.value_or(""));
      std::vector<Snippet> rows;
      while (s.next())
        rows.push_back({s.num(), s.str(1), s.str(2), s.str(3)});
      return rows;
    });
  }
  Ack save(const Snippet &s) override {
    return write([&]() -> Id {
      utf8(s.group);
      utf8(s.name);
      utf8(s.text);
      if (s.id) {
        run(db, "UPDATE snippets SET category=?,name=?,body=? WHERE id=?",
            s.group, s.name, s.text, s.id);
        changed(s.id);
        return s.id;
      }
      run(db, "INSERT INTO snippets(category,name,body) VALUES(?,?,?)", s.group,
          s.name, s.text);
      return sqlite3_last_insert_rowid(db);
    });
  }
  Ack erase_unchanged(const Snippet& target) override {
    return write([&]{run(db,"DELETE FROM snippets WHERE id=? AND category=? AND name=? AND body=?",target.id,target.group,target.name,target.text);
      changed(target.id);return target.id;});
  }
  Ack move_snippet(Id id,const std::string& group,bool up) override {
    return write([&]{require(id>0);utf8(group);Statement row(db,"SELECT coalesce(p.pos,-s.id) FROM snippets s LEFT JOIN snippet_positions p ON p.event=s.id WHERE s.id=? AND s.category=?",id,group);
      require(row.next(),Error::missing);const Id pos=row.num();
      std::string sel="SELECT s.id,coalesce(p.pos,-s.id) as o FROM snippets s LEFT JOIN snippet_positions p ON p.event=s.id WHERE s.category=? AND coalesce(p.pos,-s.id)";
      sel+=up?"<? ORDER BY o DESC LIMIT 1":">? ORDER BY o LIMIT 1";
      Statement adj(db,sel.c_str(),group,pos);require(adj.next(),Error::missing);const Id other=adj.num(),newPos=adj.num(1);
      const char* sql="INSERT INTO snippet_positions(event,pos) VALUES(?,?) ON CONFLICT(event) DO UPDATE SET pos=excluded.pos";
      run(db,sql,id,newPos);run(db,sql,other,pos);return id;});
  }
  Ack erase_snippet(Id id) override {
    return write([&] {
      run(db, "DELETE FROM snippets WHERE id=?", id);
      changed(id);
      return id;
    });
  }
  Result<Limits> limits() override {
    return guard([&] { return settings(db); });
  }
  Ack configure(const Limits &l) override {
    return write([&] {
      require(std::max({l.texts, l.images, l.files, l.image_bytes,
                        l.age_days}) <= INT64_MAX);
      run(db,
          "UPDATE settings SET texts=?,images=?,files=?,bytes=?,days=? WHERE "
          "id=1",
          l.texts, l.images, l.files, l.image_bytes, l.age_days);
      trim(db, l);
      return 0;
    });
  }
  Result<Usage> usage() override {
    return guard([&] {
      Usage u{};
      Statement s(db, "SELECT n,bytes FROM totals ORDER BY kind");
      s.expect();
      u.texts = s.num();
      s.expect();
      u.images = s.num();
      u.image_bytes = s.num(1);
      s.expect();
      u.files = s.num();
      for (auto suffix : {"", "-wal", "-shm", "-journal"}) {
        auto file = path;
        file += suffix;
        if (fs::exists(file))
          u.disk_bytes += fs::file_size(file);
      }
      return u;
    });
  }
};
} // namespace
Result<std::unique_ptr<Store>> open_store(const std::string &dir,
                                          Pictures *pictures) {
  return detail::guard([&]() -> std::unique_ptr<Store> {
    return std::make_unique<Database>(detail::root(dir) / "clipboard.db",
                                      pictures);
  });
}
} // namespace clipvionyx
