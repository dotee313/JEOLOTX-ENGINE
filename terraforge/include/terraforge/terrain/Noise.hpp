#ifndef TERRAFORGE_TERRAIN_NOISE_HPP
#define TERRAFORGE_TERRAIN_NOISE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "terraforge/core/Types.hpp"

// Dependency-free, deterministic terrain noise.  Every function is a pure
// function of its arguments: no global state, no rand(), no lookup tables.
namespace tf::terrain::noise {

struct Vec2 {
  f32 x = 0.f;
  f32 y = 0.f;
};

inline u32 hash2i(int x, int y, unsigned seed) noexcept {
  u32 h = static_cast<u32>(x) * 0x27D4EB2Du;
  h ^= static_cast<u32>(y) * 0x165667B1u;
  h ^= static_cast<u32>(seed) * 0x9E3779B9u + 0x85EBCA6Bu;
  h ^= h >> 16;
  h *= 0x7FEB352Du;
  h ^= h >> 15;
  h *= 0x846CA68Bu;
  h ^= h >> 16;
  return h;
}

inline f32 unitFromHash(u32 h) noexcept {
  return static_cast<f32>(h >> 8) * (1.f / 16777216.f);
}

inline f32 lerp(f32 a, f32 b, f32 t) noexcept { return a + (b - a) * t; }

inline f32 smoothstep(f32 edge0, f32 edge1, f32 x) noexcept {
  const f32 t = std::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

inline f32 valueNoise(f32 x, f32 y, unsigned seed) noexcept {
  const int ix = static_cast<int>(std::floor(x));
  const int iy = static_cast<int>(std::floor(y));
  const f32 fx = x - static_cast<f32>(ix);
  const f32 fy = y - static_cast<f32>(iy);
  const f32 u = fx * fx * (3.f - 2.f * fx);
  const f32 v = fy * fy * (3.f - 2.f * fy);

  const f32 a = unitFromHash(hash2i(ix, iy, seed));
  const f32 b = unitFromHash(hash2i(ix + 1, iy, seed));
  const f32 c = unitFromHash(hash2i(ix, iy + 1, seed));
  const f32 d = unitFromHash(hash2i(ix + 1, iy + 1, seed));
  return lerp(lerp(a, b, u), lerp(c, d, u), v);
}

// Five-octave fractional Brownian motion by default; the octave count is
// parameterised for callers that need a cheaper preview.
inline f32 fbm(f32 x, f32 y, unsigned seed, int octaves = 5) noexcept {
  f32 sum = 0.f;
  f32 amplitude = 1.f;
  f32 norm = 0.f;
  for (int octave = 0; octave < std::max(1, octaves); ++octave) {
    const unsigned octaveSeed =
        seed + static_cast<unsigned>(octave) * 0x9E3779B9u;
    sum += amplitude * valueNoise(x, y, octaveSeed);
    norm += amplitude;
    x *= 2.f;
    y *= 2.f;
    amplitude *= 0.5f;
  }
  return norm > 0.f ? sum / norm : 0.f;
}

inline f32 fbm5(f32 x, f32 y, unsigned seed) noexcept {
  return fbm(x, y, seed, 5);
}

inline f32 ridgedMultifractal(f32 x, f32 y, unsigned seed,
                              int octaves = 5) noexcept {
  f32 sum = 0.f;
  f32 weight = 1.f;
  f32 norm = 0.f;
  for (int octave = 0; octave < std::max(1, octaves); ++octave) {
    const unsigned octaveSeed =
        seed ^ (static_cast<unsigned>(octave) * 0x85EBCA6Bu);
    f32 ridge = 1.f - std::abs(2.f * valueNoise(x, y, octaveSeed) - 1.f);
    ridge *= ridge;
    sum += weight * ridge;
    norm += weight;
    weight = std::clamp(ridge, 0.f, 1.f);
    x *= 2.f;
    y *= 2.f;
  }
  return norm > 0.f ? sum / norm : 0.f;
}

inline f32 ridged(f32 x, f32 y, unsigned seed) noexcept {
  return ridgedMultifractal(x, y, seed, 5);
}

// Unsquared ridged fBm: useful when a ridge field should keep the same mean
// as ordinary fBm (e.g. for continent-scale elevation masks).
inline f32 ridgedFbm(f32 x, f32 y, unsigned seed,
                     int octaves = 5) noexcept {
  f32 sum = 0.f;
  f32 amplitude = 1.f;
  f32 norm = 0.f;
  for (int octave = 0; octave < std::max(1, octaves); ++octave) {
    const unsigned octaveSeed =
        seed ^ (static_cast<unsigned>(octave) * 0x85EBCA6Bu);
    const f32 n = valueNoise(x, y, octaveSeed);
    sum += amplitude * (1.f - std::abs(2.f * n - 1.f));
    norm += amplitude;
    x *= 2.f;
    y *= 2.f;
    amplitude *= 0.5f;
  }
  return norm > 0.f ? sum / norm : 0.f;
}

// Two independent fBm fields (qx, qy) displace the sample coordinates, then a
// second pair re-samples the displacement so warped features stay connected.
// `strength` and `scale` are expressed in the same units as x/y (tiles).
inline Vec2 domainWarp(f32 x, f32 y, unsigned seed, f32 strength = 28.f,
                       f32 scale = 96.f) noexcept {
  const f32 nx = x / scale;
  const f32 ny = y / scale;
  const f32 qx = fbm(nx + 13.7f, ny - 8.2f, seed ^ 0x9E3779B9u);
  const f32 qy = fbm(nx - 31.4f, ny + 17.9f, seed ^ 0x85EBCA6Bu);
  const f32 wx = (strength / scale) * (2.f * qx - 1.f);
  const f32 wy = (strength / scale) * (2.f * qy - 1.f);
  const f32 rx = fbm(nx + wx + 5.1f, ny + wy - 3.3f, seed ^ 0xC2B2AE35u);
  const f32 ry = fbm(nx - wy - 21.7f, ny + wx + 9.4f, seed ^ 0x27D4EB2Fu);
  return Vec2{x + strength * (2.f * rx - 1.f),
              y + strength * (2.f * ry - 1.f)};
}

inline f32 warpedFbm(f32 x, f32 y, unsigned seed, f32 noiseScale = 96.f,
                     f32 warpStrength = 28.f, f32 warpScale = 96.f) noexcept {
  const Vec2 warped = domainWarp(x, y, seed, warpStrength, warpScale);
  return fbm(warped.x / noiseScale, warped.y / noiseScale,
             seed ^ 0x51ED270Bu, 5);
}

}  // namespace tf::terrain::noise

// Convenience class-style facade for callers that prefer Noise::fbm(...).
namespace tf::terrain {

struct Noise {
  using Vec2 = noise::Vec2;

  static f32 value(f32 x, f32 y, unsigned seed) noexcept {
    return noise::valueNoise(x, y, seed);
  }
  static f32 fbm(f32 x, f32 y, unsigned seed, int octaves = 5) noexcept {
    return noise::fbm(x, y, seed, octaves);
  }
  static f32 fbm5(f32 x, f32 y, unsigned seed) noexcept {
    return noise::fbm5(x, y, seed);
  }
  static f32 ridged(f32 x, f32 y, unsigned seed) noexcept {
    return noise::ridgedMultifractal(x, y, seed, 5);
  }
  static f32 ridgedFbm(f32 x, f32 y, unsigned seed,
                       int octaves = 5) noexcept {
    return noise::ridgedFbm(x, y, seed, octaves);
  }
  static f32 ridgedMultifractal(f32 x, f32 y, unsigned seed,
                                int octaves = 5) noexcept {
    return noise::ridgedMultifractal(x, y, seed, octaves);
  }
  static Vec2 domainWarp(f32 x, f32 y, unsigned seed, f32 strength = 28.f,
                         f32 scale = 96.f) noexcept {
    return noise::domainWarp(x, y, seed, strength, scale);
  }
};

inline f32 valueNoise(f32 x, f32 y, unsigned seed) noexcept {
  return noise::valueNoise(x, y, seed);
}
inline f32 fbm(f32 x, f32 y, unsigned seed, int octaves = 5) noexcept {
  return noise::fbm(x, y, seed, octaves);
}
inline f32 fbm5(f32 x, f32 y, unsigned seed) noexcept {
  return noise::fbm5(x, y, seed);
}
inline f32 ridgedMultifractal(f32 x, f32 y, unsigned seed,
                              int octaves = 5) noexcept {
  return noise::ridgedMultifractal(x, y, seed, octaves);
}
inline noise::Vec2 domainWarp(f32 x, f32 y, unsigned seed,
                              f32 strength = 28.f, f32 scale = 96.f) noexcept {
  return noise::domainWarp(x, y, seed, strength, scale);
}

}  // namespace tf::terrain

#endif  // TERRAFORGE_TERRAIN_NOISE_HPP
