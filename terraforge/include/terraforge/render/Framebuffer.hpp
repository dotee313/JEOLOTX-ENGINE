#ifndef TERRAFORGE_RENDER_FRAMEBUFFER_HPP
#define TERRAFORGE_RENDER_FRAMEBUFFER_HPP

// Simple CPU framebuffer storing tightly packed ARGB pixels (0xAARRGGBB).

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/render/PngWriter.hpp"

namespace tf {

class Framebuffer {
 public:
  Framebuffer(int w, int h)
      : w_(std::max(0, w)),
        h_(std::max(0, h)),
        pixels_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_),
                0xFF000000u) {}

  int width() const { return w_; }
  int height() const { return h_; }

  void clear(u32 argb) { std::fill(pixels_.begin(), pixels_.end(), argb); }

  void set(int x, int y, u32 argb) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    pixels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
            static_cast<std::size_t>(x)] = argb;
  }

  void rect(int x, int y, int rw, int rh, u32 argb) {
    if (rw <= 0 || rh <= 0) return;
    const long long x0 = std::max(0LL, static_cast<long long>(x));
    const long long y0 = std::max(0LL, static_cast<long long>(y));
    const long long x1 = std::min(static_cast<long long>(w_),
                                  static_cast<long long>(x) + rw);
    const long long y1 = std::min(static_cast<long long>(h_),
                                  static_cast<long long>(y) + rh);
    if (x0 >= x1 || y0 >= y1) return;
    for (long long py = y0; py < y1; ++py) {
      const std::size_t row = static_cast<std::size_t>(py) * static_cast<std::size_t>(w_);
      for (long long px = x0; px < x1; ++px) {
        pixels_[row + static_cast<std::size_t>(px)] = argb;
      }
    }
  }

  const std::vector<u32>& pixels() const { return pixels_; }

  bool writePng(const std::string& path) const {
    PngWriter writer;
    return writer.write(path, w_, h_, pixels_);
  }

 private:
  int w_ = 0;
  int h_ = 0;
  std::vector<u32> pixels_;
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_FRAMEBUFFER_HPP
