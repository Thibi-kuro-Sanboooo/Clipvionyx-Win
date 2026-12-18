#pragma once
#include "shelf_order.hpp"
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
// Freeze only the selected file and its adjacent move targets (not every PNG).
struct Identity { DWORD volume,hi,lo,sizeHi,sizeLo,timeHi,timeLo; bool operator==(const Identity&) const=default; };
inline std::optional<Identity> identity(const fs::path &file){
  HANDLE h=CreateFileW(file.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                       nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  if(h==INVALID_HANDLE_VALUE)return {};
  BY_HANDLE_FILE_INFORMATION i{};bool ok=GetFileInformationByHandle(h,&i)!=FALSE;CloseHandle(h);
  if(!ok || !regular(i.dwFileAttributes))return {};
  return Identity{i.dwVolumeSerialNumber,i.nFileIndexHigh,i.nFileIndexLow,i.nFileSizeHigh,i.nFileSizeLow,
                  i.ftLastWriteTime.dwHighDateTime,i.ftLastWriteTime.dwLowDateTime};
}
inline std::optional<Bytes> readIndex(const fs::path &dir,const wchar_t *name=fileName) {
  detail::require(safeDirectory(dir),Error::denied);
  const auto file=dir / name;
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
inline std::optional<Order> readOrder(const fs::path &dir) {
  auto bytes=readIndex(dir,orderFile);
  if(!bytes)return Order{};
  if(bytes->empty())return {};
  return decodeOrder({reinterpret_cast<const char*>(bytes->data()),bytes->size()});
}
}
