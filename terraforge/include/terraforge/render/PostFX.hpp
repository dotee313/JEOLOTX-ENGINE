#ifndef TERRAFORGE_RENDER_POSTFX_HPP
#define TERRAFORGE_RENDER_POSTFX_HPP

// Dependency-free post-processing: sun-aware colour grade, radial vignette
// and a small bright-pixel bloom kernel. All writes go through Framebuffer::set
// so out-of-bounds coordinates can never corrupt memory.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/Lighting.hpp"

namespace tf {

namespace postfx_detail {

inline u32 clampByte(f32 value) noexcept {
  return static_cast<u32>(std::clamp<long>(std::lround(value), 0L, 255L));
}

inline u32 packArgb(u32 alpha, f32 r, f32 g, f32 b) noexcept {
  return (alpha & 0xFF000000u) | (clampByte(r) << 16) |
         (clampByte(g) << 8) | clampByte(b);
}

inline std::array<f32, 3> channels(u32 argb) noexcept {
  return {static_cast<f32>((argb >> 16) & 0xFFu),
          static_cast<f32>((argb >> 8) & 0xFFu),
          static_cast<f32>(argb & 0xFFu)};
}

inline f32 luminance(const std::array<f32, 3>& c) noexcept {
  return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
}

inline f32 smooth01(f32 edge0, f32 edge1, f32 value) noexcept {
  const f32 t = std::clamp((value - edge0) / (edge1 - edge0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

}  // namespace postfx_detail

class PostFX {
 public:
  static u32 grade(u32 c, const SunState& sun) {
    using namespace postfx_detail;

    const auto source = channels(c);
    const f32 day = lighting_detail::daylight(sun);
    // Slightly darker midtones at night; near-neutral during the day.
    const f32 gamma = 1.06f - 0.10f * day;
    std::array<f32, 3> graded{};
    for (std::size_t i = 0; i < 3; ++i) {
      graded[i] = 255.f * std::pow(std::max(0.f, source[i]) / 255.f, gamma);
    }

    const f32 luma = luminance(graded);
    const f32 saturation = 1.04f + 0.08f * std::sin(6.28318530718f * sun.phase);
    for (std::size_t i = 0; i < 3; ++i) {
      graded[i] = luma + (graded[i] - luma) * saturation;
    }

    const u32 adjusted = packArgb(c & 0xFF000000u, graded[0], graded[1],
                                  graded[2]);
    return Lighting::timeOfDayTint(adjusted, sun);
  }

  static void vignette(Framebuffer& framebuffer, f32 strength = 0.35f) {
    using namespace postfx_detail;

    const int width = framebuffer.width();
    const int height = framebuffer.height();
    if (width <= 0 || height <= 0) return;

    const f32 centerX = static_cast<f32>(width - 1) * 0.5f;
    const f32 centerY = static_cast<f32>(height - 1) * 0.5f;
    const f32 maxDistance = std::sqrt(centerX * centerX + centerY * centerY);
    const f32 invDistance = maxDistance > 0.f ? 1.f / maxDistance : 0.f;
    const f32 amount = std::clamp(strength, 0.f, 1.f);

    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const f32 dx = static_cast<f32>(x) - centerX;
        const f32 dy = static_cast<f32>(y) - centerY;
        const f32 distance = std::sqrt(dx * dx + dy * dy) * invDistance;
        const f32 factor = 1.f - amount * smooth01(0.30f, 1.f, distance);
        const u32 pixel = framebuffer.pixels()[static_cast<std::size_t>(y) *
                                              static_cast<std::size_t>(width) +
                                              static_cast<std::size_t>(x)];
        const auto c = channels(pixel);
        framebuffer.set(x, y, packArgb(pixel & 0xFF000000u, c[0] * factor,
                                       c[1] * factor, c[2] * factor));
      }
    }
  }

  static void bloom(Framebuffer& framebuffer, u32 threshold = 190,
                    f32 strength = 0.25f) {
    using namespace postfx_detail;

    const int width = framebuffer.width();
    const int height = framebuffer.height();
    if (width <= 0 || height <= 0) return;

    const std::vector<u32> source = framebuffer.pixels();
    const f32 cutoff = static_cast<f32>(threshold);
    const f32 amount = std::clamp(strength, 0.f, 2.f);
    constexpr int kernel[3][3] = {{1, 2, 1}, {2, 4, 2}, {1, 2, 1}};

    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const std::size_t index = static_cast<std::size_t>(y) *
                                      static_cast<std::size_t>(width) +
                                  static_cast<std::size_t>(x);
        const u32 base = source[index];
        const auto baseChannels = channels(base);

        f32 glowR = 0.f, glowG = 0.f, glowB = 0.f, weightSum = 0.f;
        for (int dy = -1; dy <= 1; ++dy) {
          for (int dx = -1; dx <= 1; ++dx) {
            const int nx = x + dx;
            const int ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
            const u32 neighbor = source[static_cast<std::size_t>(ny) *
                                            static_cast<std::size_t>(width) +
                                        static_cast<std::size_t>(nx)];
            const auto c = channels(neighbor);
            if (luminance(c) <= cutoff) continue;
            const f32 weight = static_cast<f32>(kernel[dy + 1][dx + 1]) / 16.f;
            glowR += c[0] * weight;
            glowG += c[1] * weight;
            glowB += c[2] * weight;
            weightSum += weight;
          }
        }

        if (weightSum <= 0.f) continue;
        framebuffer.set(x, y,
                        packArgb(base & 0xFF000000u,
                                 baseChannels[0] + glowR * amount,
                                 baseChannels[1] + glowG * amount,
                                 baseChannels[2] + glowB * amount));
      }
    }
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_POSTFX_HPP
