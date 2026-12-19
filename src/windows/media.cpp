#include "media.hpp"
#include "../core/assets.hpp"
#include <bcrypt.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <ctime>
using Microsoft::WRL::ComPtr;
namespace clipvionyx {
using detail::require;
static void safe(const fs::path &path) {
  auto a = GetFileAttributesW(path.c_str());
  require(a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_REPARSE_POINT),
          Error::denied);
}
static void folder(const fs::path &path) {
  safe(path);
  fs::create_directory(path);
  safe(path);
}
struct Handle {
  HANDLE file;
  ~Handle() {
    if (file != INVALID_HANDLE_VALUE)
      CloseHandle(file);
  }
};
Bytes load_file(const fs::path &path, std::size_t maxBytes) {
  safe(path);
  Handle h{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                       OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
  LARGE_INTEGER size{};
  require(GetFileSizeEx(h.file, &size) && size.QuadPart >= 0 &&
              static_cast<std::uint64_t>(size.QuadPart) <= maxBytes,
          Error::io);
  Bytes data(size_t(size.QuadPart));
  DWORD n = 0;
  require(ReadFile(h.file, data.data(), DWORD(data.size()), &n, nullptr) &&
              n == data.size(),
          Error::io);
  return data;
}
void atomic_save(const fs::path &path, const Bytes &data, bool replace) {
  safe(path);
  auto tmp = path;
  tmp += L".part";
  safe(tmp);
  // Replaceable settings and cache files have one writer. A previous
  // interrupted write leaves the committed file intact.
  if (replace && fs::exists(tmp))
    require(DeleteFileW(tmp.c_str()) != FALSE, Error::io);
  {
    Handle h{CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr)};
    require(h.file != INVALID_HANDLE_VALUE, Error::io);
    DWORD n = 0;
    if (!WriteFile(h.file, data.data(), DWORD(data.size()), &n, nullptr) ||
        n != data.size() || !FlushFileBuffers(h.file)) {
      CloseHandle(h.file);
      h.file = INVALID_HANDLE_VALUE;
      DeleteFileW(tmp.c_str());
      throw Failure{Error::io};
    }
  }
  if (!MoveFileExW(tmp.c_str(), path.c_str(),
                   MOVEFILE_WRITE_THROUGH |
                       (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
    DeleteFileW(tmp.c_str());
    throw Failure{Error::io};
  }
}
static std::string digest(const Bytes &bytes) {
  BYTE hash[32];
  BCRYPT_ALG_HANDLE provider{};
  require(BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM,
                                      nullptr, 0) >= 0);
  auto rc = BCryptHash(provider, nullptr, 0, const_cast<BYTE *>(bytes.data()),
                       ULONG(bytes.size()), hash, 32);
  BCryptCloseAlgorithmProvider(provider, 0);
  require(rc >= 0);
  std::string out;
  const char *hex = "0123456789abcdef";
  for (auto b : hash) {
    out += hex[b >> 4];
    out += hex[b & 15];
  }
  return out;
}
static Bytes disk(const Image &im) {
  if (im.format == Encoding::png)
    return im.bytes;
  require(im.bytes.size() >= 40);
  BITMAPINFOHEADER h;
  memcpy(&h, im.bytes.data(), 40);
  BITMAPFILEHEADER b{
      0x4d42, DWORD(im.bytes.size() + 14), 0, 0,
      14 + h.biSize + 4 * h.biClrUsed +
          DWORD(h.biSize == 40 && h.biCompression == BI_BITFIELDS ? 12 : 0)};
  Bytes data(b.bfSize);
  memcpy(data.data(), &b, 14);
  memcpy(data.data() + 14, im.bytes.data(), im.bytes.size());
  return data;
}
Library::Library(fs::path p,bool createFolders) : dir(std::move(p)) {
  safe(dir);
  if(!createFolders)return; // Reading an archive must not create missing folders in it.
  folder(dir / "pictures");
  folder(dir / "thumbnails");
}
fs::path Library::original(const std::string &key) {
  require(key.size() == 79 && key[10] == '/' && key[4] == '-' &&
          key[7] == '-' && (key.ends_with(".png") || key.ends_with(".bmp")) &&
          key.substr(11, 64).find_first_not_of("0123456789abcdef") ==
              std::string::npos);
  for (int i = 0; i < 10; ++i)
    if (i != 4 && i != 7)
      require(key[i] >= '0' && key[i] <= '9');
  safe(dir / "pictures");
  auto path = dir / "pictures" / key;
  safe(path.parent_path());
  safe(path);
  return path;
}
std::string Library::put(const Image &im, Millis stamp) {
  require(im.bytes.size() <= 128 * 1024 * 1024 &&
          parse_image(im.bytes, im.format).has_value());
  time_t sec = stamp / 1000;
  tm date{};
  require(localtime_s(&date, &sec) == 0);
  char day[12];
  require(strftime(day, sizeof(day), "%Y-%m-%d", &date) == 10);
  auto data = disk(im);
  std::string key = std::string(day) + "/" + digest(data) +
                    (im.format == Encoding::png ? ".png" : ".bmp");
  auto path = original(key);
  folder(path.parent_path());
  if (fs::exists(path))
    require(load_file(path) == data, Error::corrupt);
  else
    atomic_save(path, data);
  return key;
}
Bytes Library::get(const std::string &key, Encoding fmt) {
  auto data = load_file(original(key));
  require(digest(data) == key.substr(11, 64), Error::corrupt);
  if (fmt != Encoding::png) {
    require(data.size() >= 54 && key.ends_with(".bmp"));
    data.erase(data.begin(), data.begin() + 14);
  }
  return data;
}
bool Library::drop(const std::string &key) {
  std::unique_lock hold(snapshot, std::try_to_lock);
  if (!hold)
    return false; // Durable deletion ledger retries after backup.
  auto path = original(key);
  safe(dir / "thumbnails");
  if (fs::exists(path)) {
    if (digest(load_file(path)) != key.substr(11, 64))
      return false;
    fs::remove(path);
  }
  fs::remove(dir / "thumbnails" /
             (key.substr(0, 10) + "-" + key.substr(11, 64) + ".bmp"));
  return true;
}
void Library::recover() {
  auto conn = detail::connect(dir / "clipboard.db", SQLITE_OPEN_READONLY);
  {
    detail::Statement missing(conn.get(), "SELECT DISTINCT file FROM assets");
    while (missing.next()) {
      auto path = original(missing.str());
      if (!fs::exists(path)) {
        auto k = missing.str();
        auto recovered =
            dir / "recovery" / (k.substr(0, 10) + "-" + k.substr(11));
        safe(dir / "recovery");
        if (fs::exists(recovered) &&
            digest(load_file(recovered)) == k.substr(11, 64)) {
          folder(path.parent_path());
          fs::rename(recovered, path);
        }
      }
    }
  }
  for (auto &day : fs::directory_iterator(dir / "pictures")) {
    safe(day.path());
    if (!day.is_directory())
      continue;
    for (auto &f : fs::directory_iterator(day.path())) {
      auto name = utf8(f.path().filename().wstring());
      if (!name.ends_with(".png") && !name.ends_with(".bmp") &&
          !name.ends_with(".part"))
        continue;
      auto key = utf8(day.path().filename().wstring()) + "/" + name;
      auto finalKey =
          key.ends_with(".part") ? key.substr(0, key.size() - 5) : key;
      try {
        original(finalKey);
      } catch (...) {
        continue;
      }
      if (key == finalKey && detail::managed(conn.get(), key))
        continue;
      safe(f.path());
      folder(dir / "recovery");
      auto out = dir / "recovery" / (key.substr(0, 10) + "-" + name);
      if (!fs::exists(out))
        fs::rename(f.path(), out);
    }
  }
}
static void ok(HRESULT hr) { require(SUCCEEDED(hr), Error::io); }
Image dib32(int w, int h) {
  require(w > 0 && h > 0 && 1LL * w * h <= 32000000);
  Image out{Encoding::dib, UINT(w), UINT(h), Bytes(40 + size_t(w) * h * 4)};
  BITMAPINFOHEADER b{40, w, -h, 1, 32};
  memcpy(out.bytes.data(), &b, 40);
  return out;
}
Image raster(const Image &im, int maxSide) {
  auto bytes = disk(im);
  ComPtr<IWICImagingFactory> f;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICBitmapScaler> scale;
  ComPtr<IWICFormatConverter> cv;
  ok(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                      IID_PPV_ARGS(&f)));
  ok(f->CreateStream(&stream));
  ok(stream->InitializeFromMemory(bytes.data(), DWORD(bytes.size())));
  ok(f->CreateDecoder(im.format == Encoding::png ? GUID_ContainerFormatPng
                                                 : GUID_ContainerFormatBmp,
                      nullptr, &decoder));
  ok(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand));
  ok(decoder->GetFrame(0, &frame));
  UINT w, h;
  ok(frame->GetSize(&w, &h));
  require(w && h && 1ULL * w * h <= 40000000);
  if (maxSide && std::max(w, h) > UINT(maxSide)) {
    auto side = std::max(w, h);
    w = std::max(1u, UINT(1ULL * w * maxSide / side));
    h = std::max(1u, UINT(1ULL * h * maxSide / side));
  }
  Image out = dib32(w, h);
  ok(f->CreateBitmapScaler(&scale));
  ok(scale->Initialize(frame.Get(), w, h, WICBitmapInterpolationModeLinear));
  ok(f->CreateFormatConverter(&cv));
  ok(cv->Initialize(scale.Get(), GUID_WICPixelFormat32bppBGRA,
                    WICBitmapDitherTypeNone, nullptr, 0,
                    WICBitmapPaletteTypeCustom));
  ok(cv->CopyPixels(nullptr, w * 4, w * h * 4, out.bytes.data() + 40));
  return out;
}
Image Library::thumb(Store &db, Id id) {
  auto res = db.picture(id);
  require(res.index() == 1);
  auto key = std::get<1>(res);
  original(key);
  safe(dir / "thumbnails");
  auto path = dir / "thumbnails" /
              (key.substr(0, 10) + "-" + key.substr(11, 64) + ".bmp");
  if (fs::exists(path) && fs::file_size(path) <= 160000) {
    auto data = load_file(path);
    if (data.size() > 54)
      if (auto im =
              parse_image({data.data() + 14, data.size() - 14}, Encoding::dib))
        return *im;
  }
  // Do not fetch 16 MiB encoded originals just to generate a thumbnail.
  auto fmt=key.ends_with(".png")?Encoding::png:Encoding::dib;
  auto verifiedBytes=get(key,fmt);auto display=parse_image(verifiedBytes,fmt);
  require(display.has_value(),Error::corrupt);
  auto miniature=raster(*display,176);
  atomic_save(path, disk(miniature), true);
  return miniature;
}
// Input is the owned top-down BGRA raster produced by WIC. Encoding directly
// avoids discarding alpha by decoding a legacy BI_RGB header a second time.
static Bytes encodeRaster(Image im, bool jpeg, int quality,bool pinnedPng) {
  require(!jpeg || (quality >= 1 && quality <= 100));
  require(im.format==Encoding::dib && im.width && im.height &&
          uint64_t(im.width)*im.height<=32000000 &&
          im.bytes.size()==40+uint64_t(im.width)*im.height*4);
  ComPtr<IWICImagingFactory> f;
  ComPtr<IStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  ComPtr<IPropertyBag2> options;
  ok(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                      IID_PPV_ARGS(&f)));
  ok(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
  if(pinnedPng) ok(CoCreateInstance(CLSID_WICPngEncoder,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&encoder)));
  else ok(f->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng,
                      nullptr, &encoder));
  ok(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
  ok(encoder->CreateNewFrame(&frame, &options));
  if (jpeg) {
    PROPBAG2 prop{};
    prop.pstrName = const_cast<wchar_t *>(L"ImageQuality");
    VARIANT val{};
    val.vt = VT_R4;
    val.fltVal = quality / 100.f;
    ok(options->Write(1, &prop, &val));
  }
  ok(frame->Initialize(options.Get()));
  ok(frame->SetSize(im.width, im.height));
  auto fmt = jpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
  ok(frame->SetPixelFormat(&fmt));
  if (!jpeg && IsEqualGUID(fmt,GUID_WICPixelFormat32bppRGBA)) {
    for(size_t i=40;i<im.bytes.size();i+=4)std::swap(im.bytes[i],im.bytes[i+2]);
  } else require(IsEqualGUID(fmt,jpeg?GUID_WICPixelFormat24bppBGR:GUID_WICPixelFormat32bppBGRA),Error::unsupported);
  auto p = im.bytes.data() + 40;
  auto n = im.width * im.height;
  if (jpeg)
    for (UINT i = 0; i < n; i++)
      memmove(p + i * 3, p + i * 4, 3);
  auto stride = im.width * (jpeg ? 3 : 4);
  ok(frame->WritePixels(im.height, stride, stride * im.height, p));
  ok(frame->Commit());
  ok(encoder->Commit());
  STATSTG st{};
  ok(stream->Stat(&st, STATFLAG_NONAME));
  require(st.cbSize.QuadPart < 160 * 1024 * 1024);
  Bytes data(st.cbSize.LowPart);
  ok(stream->Seek({}, STREAM_SEEK_SET, nullptr));
  ULONG got = 0;
  ok(stream->Read(data.data(), ULONG(data.size()), &got));
  require(got == data.size());
  return data;
}
Bytes encodeImportPng(Image im) {
  return encodeRaster(std::move(im),false,0,true);
}
Bytes encode(const Image &src, bool jpeg, int quality) {
  return encodeRaster(raster(src),jpeg,quality,false);
}
} // namespace clipvionyx
