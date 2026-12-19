#pragma once
#include <cstdint>
#include <clipvionyx/core/calendar.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace clipvionyx {
using Id = std::int64_t;
using Millis = std::int64_t;
enum class Kind { text, image, files };
enum class Origin { clipboard, edited, drop };
enum class Encoding { png, dib_v5, dib };
enum class Operation { unknown, copy, cut };
enum class FileType { unknown, file, folder };
struct Original {std::string ext;std::uint32_t frames;std::vector<std::uint8_t> bytes;};
inline const wchar_t* clipboard_name(std::string_view ext){
 if(ext=="png")return L"PNG";if(ext=="apng")return L"image/apng";if(ext=="jpg")return L"image/jpeg";if(ext=="gif")return L"GIF";
 if(ext=="svg")return L"image/svg+xml";if(ext=="webp")return L"image/webp";if(ext=="tif")return L"image/tiff";if(ext=="bmp")return L"image/bmp";if(ext=="dib")return L"image/x-dib";
 if(ext=="ico")return L"image/x-icon";if(ext=="heic")return L"image/heic";if(ext=="avif")return L"image/avif";return nullptr;
}
struct Image {
  Encoding format;
  std::uint32_t width, height;
  std::vector<std::uint8_t> bytes;
  std::shared_ptr<const Original> original{};
};
struct Item {
  std::string path, name;
  FileType type = FileType::unknown;
  std::optional<std::uint64_t> size;
};
struct Files {
  Operation operation;
  std::vector<Item> items;
};
using Payload = std::variant<std::string, Image, Files>;
struct Event {
  Millis utc_ms;
  std::uint32_t sequence;
  std::string source;
  Origin origin;
  Payload payload;
  Id retain_source = 0; // edit-only: abort if trimming would eject the source
};
enum class Error {
  invalid,
  busy,
  denied,
  full,
  corrupt,
  unsupported,
  missing,
  io,
  internal
};
struct Failure {
  Error code;
  int native_code = 0;
};
template <class T> using Result = std::variant<Failure, T>;
struct Committed {
  Id id;
};
using Ack = Result<Committed>;
struct Query {
  std::string contains;
  Id before = 0;
  std::uint32_t limit = 36;
  bool pinned_only = false;
  std::string source;
  Millis since = 0;
  std::uint32_t min_chars = 0;
  int snippet_order = 0;
  Id offset = 0;
  bool strict_search = false;
  Millis until = 0;
  std::optional<std::string> snippet_group{}; // exclusive; zero means unbounded
};
struct Row {
  Id id;
  Millis utc_ms;
  std::string source, preview;
  bool pinned;
  std::uint32_t width, height, item_count;
  Operation operation;
};
struct Snippet {
  Id id;
  std::string group, name, text;
};
struct Limits {
  std::uint64_t texts = 10000, images = 5000, files = 10000;
  std::uint64_t image_bytes = 2500000000ULL, age_days = 0;
};
struct Usage {
  std::uint64_t texts, images, files, image_bytes, disk_bytes;
};
class Pictures {
public:
  virtual ~Pictures() = default;
  virtual std::string put(const Image &, Millis) = 0;
  virtual std::vector<std::uint8_t> get(const std::string &, Encoding) = 0;
  virtual bool drop(const std::string &) = 0;
};
class Store {
public:
  virtual ~Store() = default;
  virtual Result<std::string> picture(Id) = 0;
  virtual Ack annotate(Id, const std::string &) = 0;
  // For a newly captured image only. Never overwrite a user annotation.
  virtual Ack annotateCaptured(Id, const std::string &) = 0;
  virtual Ack append(const Event &) = 0;
  virtual Result<std::vector<Row>> list(Kind, const Query &) = 0;
  virtual Result<calendar::Counts> counts(Kind,calendar::Month) = 0;
  virtual Result<Event> read(Id) = 0;
  virtual Ack pin(Id, bool) = 0;
  virtual Ack clear_history() = 0;
  virtual Ack erase(Id) = 0;
  // One page, one kind, all or nothing. Pinned records may not be batch removed.
  virtual Ack erase_page(Kind, const std::vector<Id> &) = 0;
  virtual Ack reused(Id, Millis utc_ms) = 0;
  virtual Result<std::vector<Snippet>> snippets(const Query &) = 0;
  virtual Ack save(const Snippet &) = 0;
  virtual Ack erase_snippet(Id) = 0;
  virtual Ack erase_unchanged(const Snippet&) = 0;
  virtual Ack move_snippet(Id, const std::string& group, bool up) = 0;
  virtual Result<Limits> limits() = 0;
  virtual Ack configure(const Limits &) = 0;
  virtual Result<Usage> usage() = 0;
};
Result<std::unique_ptr<Store>>
open_store(const std::string &absolute_data_dir_utf8,
           Pictures *pictures = nullptr);
} // namespace clipvionyx
