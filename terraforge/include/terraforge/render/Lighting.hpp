#ifndef TERRAFORGE_RENDER_LIGHTING_HPP
#define TERRAFORGE_RENDER_LIGHTING_HPP

// Directional lighting, sky occlusion and time-of-day colour grading helpers.
// All functions are deterministic and depend only on their inputs.

#include <algorithm>
#include <array>
#include <cmath>

#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"

namespace tf {

struct SunState {
  f32 phase = 0.25f;    // 0..1 over a full day
  f32 azimuth = 0.7f;   // radians
  f32 altitude = 0.6f;  // radians, >0 day, <0 night
};

namespace lighting_detail {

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

inline f32 heightAt(const World& world, int x, int y) noexcept {
  const Tile* tile = world.tileAt(x, y);
  return tile == nullptr ? 0.f : std::clamp(tile->elevation, 0.f, 1.f);
}

inline f32 daylight(const SunState& sun) noexcept {
  return std::clamp((std::sin(sun.altitude) + 0.10f) / 0.60f, 0.f, 1.f);
}

}  // namespace lighting_detail

class Lighting {
 public:
  static f32 hillshade(const World& world, int x, int y,
                       const SunState& sun) {
    using namespace lighting_detail;

    const f32 dzdx = 0.5f * (heightAt(world, x + 1, y) -
                             heightAt(world, x - 1, y));
    const f32 dzdy = 0.5f * (heightAt(world, x, y + 1) -
                             heightAt(world, x, y - 1));

    // Surface normal of the height field (-dz/dx, -dz/dy, 1).
    const f32 nx = -dzdx * 8.f;
    const f32 ny = -dzdy * 8.f;
    const f32 invLength = 1.f / std::sqrt(nx * nx + ny * ny + 1.f);

    const f32 cosAltitude = std::cos(sun.altitude);
    const f32 sx = cosAltitude * std::cos(sun.azimuth);
    const f32 sy = cosAltitude * std::sin(sun.azimuth);
    const f32 sz = std::sin(sun.altitude);

    const f32 ndotl = std::max(
        0.f, (nx * sx + ny * sy + sz) * invLength);
    return std::clamp(0.35f + 0.90f * ndotl, 0.35f, 1.25f);
  }

  static f32 ambientOcclusion(const World& world, int x, int y) {
    using namespace lighting_detail;

    const f32 center = heightAt(world, x, y);
    constexpr int offsets[8][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1},
        {-1, -1}, {-1, 1}, {1, -1}, {1, 1}};

    f32 occlusion = 0.f;
    for (int i = 0; i < 8; ++i) {
      const bool diagonal = (std::abs(offsets[i][0]) +
                             std::abs(offsets[i][1])) == 2;
      const f32 weight = diagonal ? 0.7f : 1.f;
      const f32 higher = heightAt(world, x + offsets[i][0],
                                  y + offsets[i][1]) - center;
      occlusion += std::max(0.f, higher) * weight;
    }

    const f32 shadow = std::clamp(occlusion / 2.f, 0.f, 1.f);
    return std::clamp(1.f - 0.4f * shadow, 0.6f, 1.f);
  }

  static u32 timeOfDayTint(u32 argb, const SunState& sun) {
    using namespace lighting_detail;

    const f32 day = daylight(sun);
    const f32 phase = sun.phase - std::floor(sun.phase);
    const f32 solar = std::sin(6.28318530718f * phase);
    // Warm at dawn/dusk, cool at night; brightness falls off after sunset.
    const f32 warmth = std::clamp(1.f - std::abs(solar), 0.f, 1.f) * day;

    const f32 brightness = 0.55f + 0.45f * day;
    const f32 red = brightness * (1.f + 0.12f * warmth);
    const f32 green = brightness * (1.f + 0.02f * warmth);
    const f32 blue = brightness * (1.f - 0.18f * warmth + 0.20f * (1.f - day));

    const auto c = channels(argb);
    return packArgb(argb & 0xFF000000u, c[0] * red, c[1] * green,
                    c[2] * blue);
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_LIGHTING_HPP
