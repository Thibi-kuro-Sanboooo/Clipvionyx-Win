#include "tools.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Media.Ocr.h>
namespace clipvionyx {
bool ocrAvailable(bool english) {
  try {
    return winrt::Windows::Media::Ocr::OcrEngine::IsLanguageSupported(
        winrt::Windows::Globalization::Language(english ? L"en-US" : L"ja-JP"));
  } catch (...) {
    return false;
  }
}
std::wstring recognize(const Image &src, bool english) {
  using namespace winrt::Windows;
  using namespace Graphics::Imaging;
  auto im = raster(src, 3200);
  auto engine = Media::Ocr::OcrEngine::TryCreateFromLanguage(
      Globalization::Language(english ? L"en-US" : L"ja-JP"));
  if (!engine)
    throw Failure{Error::unsupported};
  Storage::Streams::DataWriter writer;
  writer.WriteBytes({im.bytes.data() + 40, im.bytes.data() + im.bytes.size()});
  auto bitmap = SoftwareBitmap::CreateCopyFromBuffer(
      writer.DetachBuffer(), BitmapPixelFormat::Bgra8, im.width, im.height,
      BitmapAlphaMode::Ignore);
  auto result = engine.RecognizeAsync(bitmap).get();
  std::wstring out;
  for (auto line : result.Lines()) {
    if (!out.empty())
      out += L"\r\n";
    out += line.Text().c_str();
  }
  return out;
}
} // namespace clipvionyx
