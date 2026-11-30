#ifndef TERRAFORGE_RENDER_WATERANIMATION_HPP
#define TERRAFORGE_RENDER_WATERANIMATION_HPP

// Deterministic water highlights: flow-driven river shimmer and coastal foam.
// No global time or random state is used; callers supply `time` explicitly.

#include <algorithm>
#include <array>
#include <cmath>

#include "terraforge/core/Types.hpp"

namespace tf {

namespace water_detail {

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

inline u32 mixColor(u32 base, const std::array<f32, 3>& target,
                    f32 amount) noexcept {
  const f32 t = std::clamp(amount, 0.f, 1.f);
  const auto c = channels(base);
  return packArgb(base & 0xFF000000u, c[0] * (1.f - t) + target[0] * t,
                  c[1] * (1.f - t) + target[1] * t,
                  c[2] * (1.f - t) + target[2] * t);
}

}  // namespace water_detail

class WaterAnimation {
 public:
  static u32 riverColor(u32 base, f32 flow, f32 time) {
    const f32 f = std::clamp(flow, 0.f, 1.f);
    // Flow shifts the wave phase; stronger currents shimmer more.
    const f32 wave = 0.5f + 0.5f * std::sin(time * 2.3f + f * 5.f);
    const f32 shimmer = (0.05f + 0.25f * f) * wave;
    return water_detail::mixColor(base, {190.f, 226.f, 255.f}, shimmer);
  }

  static u32 coastalFoam(u32 color, f32 shoreDistance, f32 time) {
    const f32 distance = std::max(0.f, shoreDistance);
    const f32 proximity = std::clamp((2.f - distance) * 0.5f, 0.f, 1.f);
    const f32 pulse = 0.85f + 0.15f * std::sin(time * 3.f + distance * 1.7f);
    const f32 amount = std::clamp(proximity * pulse, 0.f, 1.f) * 0.65f;
    return water_detail::mixColor(color, {244.f, 250.f, 255.f}, amount);
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_WATERANIMATION_HPP
