#ifndef TERRAFORGE_RENDER_BORDER_RENDERER_HPP
#define TERRAFORGE_RENDER_BORDER_RENDERER_HPP

// Milestone 5: control-field overlay. Kingdom colours are blended by control
// strength; lawless frontier is dark and desaturated; contested tiles pulse.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/render/Framebuffer.hpp"

namespace tf {
namespace border_detail {

inline u32 packRgb(f32 r, f32 g, f32 b) noexcept {
  const auto byte = [](f32 v) -> u32 {
    return static_cast<u32>(std::clamp<long>(std::lround(v), 0L, 255L));
  };
  return 0xFF000000u | (byte(r) << 16) | (byte(g) << 8) | byte(b);
}

inline std::array<f32, 3> channels(u32 color) noexcept {
  return {static_cast<f32>((color >> 16) & 0xFFu),
          static_cast<f32>((color >> 8) & 0xFFu),
          static_cast<f32>(color & 0xFFu)};
}

inline u32 mixColor(u32 a, u32 b, f32 t) noexcept {
  t = std::clamp(t, 0.f, 1.f);
  const auto ca = channels(a);
  const auto cb = channels(b);
  return packRgb(ca[0] * (1.f - t) + cb[0] * t,
                 ca[1] * (1.f - t) + cb[1] * t,
                 ca[2] * (1.f - t) + cb[2] * t);
}

}  // namespace border_detail

class BorderRenderer {
 public:
  static void draw(Framebuffer& fb, const ControlField& field,
                   const std::vector<u32>& kingdomColors, f32 time = 0.f,
                   f32 scale = 1.f) {
    namespace bd = border_detail;

    const f64 pixelScale = std::isfinite(scale) && scale > 0.f
                               ? static_cast<f64>(scale)
                               : 1.0;
    const int tilesX = field.width();
    const int tilesY = field.height();
    const u32 neutralColor = bd::packRgb(64.f, 70.f, 78.f);
    const u32 contestedColor = bd::packRgb(255.f, 214.f, 86.f);
    const f32 pulse = std::isfinite(time)
                          ? 0.5f + 0.5f * std::sin(3.f * time + 0.7f)
                          : 0.5f;

    for (int py = 0; py < fb.height(); ++py) {
      for (int px = 0; px < fb.width(); ++px) {
        const int tx = static_cast<int>(
            std::floor(static_cast<f64>(px) / pixelScale));
        const int ty = static_cast<int>(
            std::floor(static_cast<f64>(py) / pixelScale));
        if (tx < 0 || ty < 0 || tx >= tilesX || ty >= tilesY) {
          fb.set(px, py, neutralColor);
          continue;
        }

        const int tileIndex = tx + ty * tilesX;
        f32 r = 0.f, g = 0.f, b = 0.f, total = 0.f, strongest = 0.f;
        int aboveThreshold = 0;
        for (int k = 0; k < field.kingdomCount(); ++k) {
          const f32 weight = field.get(k, tileIndex);
          if (!std::isfinite(weight) || weight <= 0.f) {
            continue;
          }
          strongest = std::max(strongest, weight);
          if (weight > 0.2f) {
            ++aboveThreshold;
          }
          if (static_cast<std::size_t>(k) < kingdomColors.size()) {
            const auto color = bd::channels(kingdomColors[static_cast<std::size_t>(k)]);
            r += color[0] * weight;
            g += color[1] * weight;
            b += color[2] * weight;
            total += weight;
          }
        }

        u32 color = total > 0.f ? bd::packRgb(r / total, g / total, b / total)
                                : neutralColor;

        // Lawless frontier: pull towards a dim grey instead of a kingdom hue.
        if (strongest <= 0.3f) {
          const auto c = bd::channels(color);
          const f32 luma = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
          color = bd::packRgb((0.45f * c[0] + 0.55f * luma) * 0.58f,
                              (0.45f * c[1] + 0.55f * luma) * 0.58f,
                              (0.45f * c[2] + 0.55f * luma) * 0.58f);
        }

        // Contested border: time-varying highlight over the blended colours.
        if (aboveThreshold >= 2) {
          color = bd::mixColor(color, contestedColor,
                               0.18f + 0.42f * pulse);
        }
        fb.set(px, py, color);
      }
    }
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_BORDER_RENDERER_HPP
