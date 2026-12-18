#pragma once
#include "image_shelf.hpp"
#include "media.hpp"
#include "../core/assets.hpp"

namespace clipvionyx::ui::image_shelf {
inline bool regular(DWORD attributes) {
  return attributes!=INVALID_FILE_ATTRIBUTES &&
      !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}
inline bool safeDirectory(const fs::path &dir) {
  const auto a=GetFileAttributesW(dir.c_str());
  return a!=INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) &&
      !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}
inline std::optional<Bytes> readIndex(const fs::path &dir) {
  detail::require(safeDirectory(dir),Error::denied);
  const auto file=dir / fileName;
  const auto a=GetFileAttributesW(file.c_str());
  if (a==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND) return {};
  detail::require(regular(a),Error::denied);
  return load_file(file,maxBytes);
}
inline std::optional<Catalog> readCatalog(const fs::path &dir) {
  const auto data=readIndex(dir);
  if (!data) return Catalog{};
  if (data->empty()) return {};
  return decode({reinterpret_cast<const char *>(data->data()),data->size()});
}
}
