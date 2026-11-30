#ifndef TERRAFORGE_RENDER_PNGWRITER_HPP
#define TERRAFORGE_RENDER_PNGWRITER_HPP

// Minimal PNG writer (8-bit RGBA, color type 6) with no external libraries.
// The zlib stream uses stored (uncompressed) blocks, so this stays tiny while
// still producing PNGs that any standard decoder (e.g. PIL) can read.

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include "terraforge/core/Types.hpp"

namespace tf {
namespace detail {

inline u32 pngCrc32(const u8* data, std::size_t len) {
  static const std::array<u32, 256> table = [] {
    std::array<u32, 256> t{};
    for (u32 i = 0; i < 256; ++i) {
      u32 c = i;
      for (int k = 0; k < 8; ++k) {
        c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      }
      t[i] = c;
    }
    return t;
  }();

  u32 c = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < len; ++i) {
    c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
  }
  return c ^ 0xFFFFFFFFu;
}

inline void pngPutBE32(std::vector<u8>& out, u32 value) {
  out.push_back(static_cast<u8>(value >> 24));
  out.push_back(static_cast<u8>(value >> 16));
  out.push_back(static_cast<u8>(value >> 8));
  out.push_back(static_cast<u8>(value));
}

inline void pngChunk(std::vector<u8>& out, const char* type,
                     const u8* data, std::size_t len) {
  pngPutBE32(out, static_cast<u32>(len));
  const std::size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  if (len != 0) {
    out.insert(out.end(), data, data + len);
  }
  pngPutBE32(out, pngCrc32(out.data() + start, out.size() - start));
}

}  // namespace detail

class PngWriter {
 public:
  bool write(const std::string& path, int w, int h,
             const std::vector<u32>& argb) {
    if (w <= 0 || h <= 0) return false;

    const std::size_t width = static_cast<std::size_t>(w);
    const std::size_t height = static_cast<std::size_t>(h);
    const std::size_t maxSize = (std::numeric_limits<std::size_t>::max)();
    if (width > maxSize / height) return false;
    const std::size_t count = width * height;
    if (argb.size() < count) return false;

    const std::size_t rowBytes = width * 4;
    if (rowBytes > maxSize - 1 || height > (maxSize - 1 - rowBytes) / (rowBytes + 1)) {
      return false;
    }

    // Raw scanlines: one filter byte (0 = none) followed by R,G,B,A.
    std::vector<u8> raw;
    raw.reserve((rowBytes + 1) * height);
    for (std::size_t y = 0; y < height; ++y) {
      raw.push_back(0);
      for (std::size_t x = 0; x < width; ++x) {
        const u32 c = argb[y * width + x];
        raw.push_back(static_cast<u8>((c >> 16) & 0xFFu));  // R
        raw.push_back(static_cast<u8>((c >> 8) & 0xFFu));   // G
        raw.push_back(static_cast<u8>(c & 0xFFu));          // B
        raw.push_back(static_cast<u8>((c >> 24) & 0xFFu));  // A
      }
    }

    // zlib wrapper: CMF/FLG for "no compression", stored blocks, Adler-32.
    std::vector<u8> z;
    z.reserve(raw.size() + 16);
    z.push_back(0x78);
    z.push_back(0x01);
    std::size_t pos = 0;
    do {
      const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
      const bool last = (pos + n == raw.size());
      z.push_back(last ? 1 : 0);  // BFINAL
      z.push_back(static_cast<u8>(n & 0xFFu));
      z.push_back(static_cast<u8>((n >> 8) & 0xFFu));
      const u32 inv = static_cast<u32>(~n) & 0xFFFFu;
      z.push_back(static_cast<u8>(inv & 0xFFu));
      z.push_back(static_cast<u8>((inv >> 8) & 0xFFu));
      z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos),
               raw.begin() + static_cast<std::ptrdiff_t>(pos + n));
      pos += n;
    } while (pos < raw.size());

    u32 a = 1, b = 0;
    for (u8 v : raw) {
      a += v;
      if (a >= 65521u) a -= 65521u;
      b += a;
      if (b >= 65521u) b -= 65521u;
    }
    detail::pngPutBE32(z, (b << 16) | a);

    std::vector<u8> out;
    static const u8 signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    out.insert(out.end(), signature, signature + 8);

    std::vector<u8> ihdr;
    ihdr.reserve(13);
    detail::pngPutBE32(ihdr, static_cast<u32>(w));
    detail::pngPutBE32(ihdr, static_cast<u32>(h));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(6);  // color type: truecolor + alpha
    ihdr.push_back(0);  // compression method
    ihdr.push_back(0);  // filter method
    ihdr.push_back(0);  // interlace method
    detail::pngChunk(out, "IHDR", ihdr.data(), ihdr.size());
    detail::pngChunk(out, "IDAT", z.data(), z.size());
    detail::pngChunk(out, "IEND", nullptr, 0);

    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    file.write(reinterpret_cast<const char*>(out.data()),
               static_cast<std::streamsize>(out.size()));
    file.flush();
    return file.good();
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_PNGWRITER_HPP
