#pragma once
#include "database.hpp"
#include <array>
#include <map>
#include <span>

namespace clipvionyx::detail {
// Inputs are supplied before capture by the host. Unknown policy must not
// accidentally opt in to persistence.
struct CapturePolicy {
  bool allowed = false, paused = false, excluded = false, temporary = false;
  bool persist() const noexcept {
    return allowed && !paused && !excluded && !temporary;
  }
};

using Fields = std::map<std::string, std::string>;
inline Result<std::string> expand(std::string_view text, const Fields &values) {
  return guard([&] {
    utf8(text);
    std::string out;
    auto append = [&](std::string_view part) {
      require(part.size() <= 16 * 1024 * 1024 - out.size());
      out.append(part);
    };
    while (!text.empty()) {
      auto start = text.find("{{");
      append(text.substr(0, start));
      if (start == text.npos)
        break;
      text.remove_prefix(start + 2);
      auto end = text.find("}}");
      require(end != text.npos && end > 0);
      auto field = values.find(std::string(text.substr(0, end)));
      require(field != values.end(), Error::missing);
      utf8(field->second);
      append(field->second);
      text.remove_prefix(end + 2);
    }
    return out;
  });
}
inline std::string lines(std::string_view text, bool windows) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\r' || text[i] == '\n') {
      if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
        ++i;
      if (windows)
        out += '\r';
      out += '\n';
    } else
      out += text[i];
  }
  return out;
}

using Pixel = std::array<std::uint8_t, 4>; // straight RGBA
inline std::string hex(Pixel p, bool alpha) {
  std::string out = "#";
  constexpr auto digits = "0123456789ABCDEF";
  for (unsigned i = 0; i < (alpha ? 4u : 3u); ++i) {
    out += digits[p[i] >> 4];
    out += digits[p[i] & 15];
  }
  return out;
}
inline Result<Pixel> parse_hex(std::string_view s) {
  return guard([&] {
    require((s.size() == 7 || s.size() == 9) && s.front() == '#');
    Pixel p{0, 0, 0, 255};
    for (size_t i = 1; i < s.size(); ++i) {
      char c = s[i];
      int v = c >= '0' && c <= '9'   ? c - '0'
              : c >= 'a' && c <= 'f' ? c - 'a' + 10
              : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                     : -1;
      require(v >= 0);
      auto &channel = p[(i - 1) / 2];
      channel = static_cast<std::uint8_t>(i % 2 ? v * 16 : channel + v);
    }
    return p;
  });
}

struct Rect {
  std::uint32_t x, y, width, height;
};
struct Raster {
  std::uint32_t width, height;
  std::vector<Pixel> pixels;
};
// Nearest-neighbour crop/resize on already decoded pixels, never in append().
inline Result<Raster> resize(const Raster &src, Rect r, std::uint32_t width,
                             std::uint32_t height) {
  return guard([&] {
    require(Number(src.width) * src.height == src.pixels.size() && r.width &&
            r.height && Number(r.x) + r.width <= src.width &&
            Number(r.y) + r.height <= src.height);
    require(width && height && Number(width) * height <= 64 * 1024 * 1024);
    Raster out{width, height, {}};
    out.pixels.reserve(Number(width) * height);
    for (Number y = 0; y < height; ++y) {
      auto row = (r.y + y * r.height / height) * src.width;
      for (Number x = 0; x < width; ++x)
        out.pixels.push_back(src.pixels[row + r.x + x * r.width / width]);
    }
    return out;
  });
}
inline Result<Bytes> grayscale(const Raster &src) {
  return guard([&] {
    require(src.width && src.height &&
            Number(src.width) * src.height == src.pixels.size());
    Bytes gray;
    gray.reserve(src.pixels.size());
    for (auto [r, g, b, a] : src.pixels) {
      // Composite on white so fully transparent text cannot leak into OCR.
      int luma = (299 * r + 587 * g + 114 * b + 500) / 1000;
      gray.push_back(
          static_cast<std::uint8_t>((luma * a + 255 * (255 - a) + 127) / 255));
    }
    return gray;
  });
}
inline Result<std::string> ocr_text(std::span<const std::string> recognized) {
  return guard([&] {
    std::string out;
    for (auto &line : recognized) {
      utf8(line);
      auto s = lines(line, false);
      while (!s.empty() && s.back() == '\n')
        s.pop_back();
      if (s.empty())
        continue;
      if (!out.empty())
        out += '\n';
      out += s;
    }
    return out;
  });
}
} // namespace clipvionyx::detail
