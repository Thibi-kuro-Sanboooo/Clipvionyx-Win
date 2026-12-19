#pragma once
#include "clipboard.hpp"
#include <filesystem>
#include <mutex>
namespace clipvionyx {
namespace fs = std::filesystem;
using Bytes = std::vector<BYTE>;
void atomic_save(const fs::path &, const Bytes &, bool replace = false);
Bytes load_file(const fs::path &, std::size_t maxBytes = 160 * 1024 * 1024);
Image raster(const Image &, int maxSide = 0);
Image dib32(int w, int h);
Bytes encodeImportPng(Image);
Bytes encode(const Image &, bool jpeg, int quality = 78);
struct Library : Pictures {
  fs::path dir;
  std::mutex snapshot;
  explicit Library(fs::path,bool createFolders=true);
  std::string put(const Image &, Millis) override;
  Bytes get(const std::string &, Encoding) override;
  bool drop(const std::string &) override;
  fs::path original(const std::string &);
  Image thumb(Store &, Id);
  void recover();
};
} // namespace clipvionyx
