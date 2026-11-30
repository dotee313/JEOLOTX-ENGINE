#ifndef TERRAFORGE_CORE_WORLD_HPP
#define TERRAFORGE_CORE_WORLD_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Chunk.hpp"
#include "Tile.hpp"
#include "Types.hpp"

namespace tf {
namespace detail {

inline u32 hash2i(int x, int y, unsigned seed) noexcept {
  u32 h = static_cast<u32>(x) * 0x9E3779B9u;
  h ^= static_cast<u32>(y) * 0x85EBCA6Bu + 0x165667B1u;
  h ^= static_cast<u32>(seed) * 0xC2B2AE35u;
  h ^= h >> 16;
  h *= 0x7FEB352Du;
  h ^= h >> 15;
  h *= 0x846CA68Bu;
  h ^= h >> 16;
  return h;
}

inline f32 unitFromHash(u32 h) noexcept {
  return static_cast<f32>(h & 0x00FFFFFFu) / static_cast<f32>(0x01000000u);
}

inline f32 lerp(f32 a, f32 b, f32 t) noexcept {
  return a + (b - a) * t;
}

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

inline f32 fbm4(f32 x, f32 y, unsigned seed) noexcept {
  f32 sum = 0.f;
  f32 amplitude = 1.f;
  f32 norm = 0.f;
  for (int octave = 0; octave < 4; ++octave) {
    const unsigned octaveSeed = seed + static_cast<unsigned>(octave) * 0x9E3779B9u;
    sum += amplitude * valueNoise(x, y, octaveSeed);
    norm += amplitude;
    x *= 2.f;
    y *= 2.f;
    amplitude *= 0.5f;
  }
  return sum / norm;
}

inline f32 ridgedFbm4(f32 x, f32 y, unsigned seed) noexcept {
  f32 sum = 0.f;
  f32 amplitude = 1.f;
  f32 norm = 0.f;
  for (int octave = 0; octave < 4; ++octave) {
    const unsigned octaveSeed = seed ^ (static_cast<unsigned>(octave) * 0x85EBCA6Bu);
    const f32 n = valueNoise(x, y, octaveSeed);
    const f32 ridge = 1.f - std::abs(2.f * n - 1.f);
    sum += amplitude * ridge;
    norm += amplitude;
    x *= 2.f;
    y *= 2.f;
    amplitude *= 0.5f;
  }
  return sum / norm;
}

inline f32 biomeAffinity(int biome, f32 elevation, f32 moisture,
                         f32 temperature) noexcept {
  f32 targetE = 0.5f, targetM = 0.5f, targetT = 0.5f;
  f32 spreadE = 0.2f, spreadM = 0.25f, spreadT = 0.25f;

  switch (static_cast<Biome>(static_cast<u8>(biome))) {
    case Biome::Ocean:
      targetE = 0.06f; targetM = 0.55f; targetT = 0.55f;
      spreadE = 0.11f; spreadM = 0.40f; spreadT = 0.40f;
      break;
    case Biome::Beach:
      targetE = 0.23f; targetM = 0.35f; targetT = 0.70f;
      spreadE = 0.07f; spreadM = 0.30f; spreadT = 0.30f;
      break;
    case Biome::Grass:
      targetE = 0.48f; targetM = 0.52f; targetT = 0.58f;
      spreadE = 0.18f; spreadM = 0.25f; spreadT = 0.28f;
      break;
    case Biome::Forest:
      targetE = 0.52f; targetM = 0.82f; targetT = 0.55f;
      spreadE = 0.18f; spreadM = 0.18f; spreadT = 0.26f;
      break;
    case Biome::Desert:
      targetE = 0.42f; targetM = 0.12f; targetT = 0.68f;
      spreadE = 0.18f; spreadM = 0.22f; spreadT = 0.32f;
      break;
    case Biome::Mountain:
      targetE = 0.86f; targetM = 0.35f; targetT = 0.38f;
      spreadE = 0.14f; spreadM = 0.30f; spreadT = 0.30f;
      break;
    case Biome::Snow:
      targetE = 0.82f; targetM = 0.50f; targetT = 0.10f;
      spreadE = 0.16f; spreadM = 0.30f; spreadT = 0.22f;
      break;
    case Biome::Wetland:
      targetE = 0.32f; targetM = 0.90f; targetT = 0.45f;
      spreadE = 0.14f; spreadM = 0.16f; spreadT = 0.28f;
      break;
    case Biome::COUNT:
      break;
  }

  const f32 de = (elevation - targetE) / spreadE;
  const f32 dm = (moisture - targetM) / spreadM;
  const f32 dt = (temperature - targetT) / spreadT;
  return std::exp(-0.5f * (de * de + dm * dm + dt * dt)) + 0.004f;
}

}  // namespace detail

class World {
 public:
  World(int widthTiles = 512, int heightTiles = 512) {
    w_ = std::max(1, widthTiles);
    h_ = std::max(1, heightTiles);
    w_ = ((w_ + CHUNK_SIZE - 1) / CHUNK_SIZE) * CHUNK_SIZE;
    h_ = ((h_ + CHUNK_SIZE - 1) / CHUNK_SIZE) * CHUNK_SIZE;
    cw_ = w_ / CHUNK_SIZE;
    ch_ = h_ / CHUNK_SIZE;

    chunks_.resize(static_cast<std::size_t>(cw_) * static_cast<std::size_t>(ch_));
    for (int cy = 0; cy < ch_; ++cy) {
      for (int cx = 0; cx < cw_; ++cx) {
        chunks_[static_cast<std::size_t>(cy) * static_cast<std::size_t>(cw_) +
                static_cast<std::size_t>(cx)].coord = Vec2i{cx, cy};
      }
    }
  }

  int width() const { return w_; }
  int height() const { return h_; }
  int chunkCols() const { return cw_; }
  int chunkRows() const { return ch_; }

  std::size_t chunkCount() const { return chunks_.size(); }

  Chunk* chunkAt(int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= cw_ || cy >= ch_) {
      return nullptr;
    }
    return &chunks_[static_cast<std::size_t>(cy) * static_cast<std::size_t>(cw_) +
                    static_cast<std::size_t>(cx)];
  }

  const Chunk* chunkAt(int cx, int cy) const {
    if (cx < 0 || cy < 0 || cx >= cw_ || cy >= ch_) {
      return nullptr;
    }
    return &chunks_[static_cast<std::size_t>(cy) * static_cast<std::size_t>(cw_) +
                    static_cast<std::size_t>(cx)];
  }

  Tile* tileAt(int x, int y) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) {
      return nullptr;
    }
    Chunk* c = chunkAt(x / CHUNK_SIZE, y / CHUNK_SIZE);
    return c == nullptr ? nullptr : &c->at(x % CHUNK_SIZE, y % CHUNK_SIZE);
  }

  const Tile* tileAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) {
      return nullptr;
    }
    const Chunk* c = chunkAt(x / CHUNK_SIZE, y / CHUNK_SIZE);
    return c == nullptr ? nullptr : &c->at(x % CHUNK_SIZE, y % CHUNK_SIZE);
  }

  void generate(unsigned seed) {
    seed_ = seed;

    constexpr int biomeCount = static_cast<int>(Biome::COUNT);
    const f32 invHeight = h_ > 1 ? 1.f / static_cast<f32>(h_ - 1) : 0.f;

    for (int cy = 0; cy < ch_; ++cy) {
      for (int cx = 0; cx < cw_; ++cx) {
        Chunk* chunk = chunkAt(cx, cy);
        if (chunk == nullptr) {
          continue;
        }

        for (int ly = 0; ly < CHUNK_SIZE; ++ly) {
          for (int lx = 0; lx < CHUNK_SIZE; ++lx) {
            const int x = cx * CHUNK_SIZE + lx;
            const int y = cy * CHUNK_SIZE + ly;
            const f32 fx = static_cast<f32>(x);
            const f32 fy = static_cast<f32>(y);

            const f32 base = detail::fbm4(fx / 96.f, fy / 96.f, seed_);
            const f32 ridge = detail::ridgedFbm4(
                fx / 160.f + 17.f, fy / 160.f - 9.f, seed_ ^ 0xA5119E33u);
            const f32 peaks = detail::smoothstep(0.72f, 0.98f, ridge);
            // Raw fBm/ridged combinations occupy a narrow band (~0.36..0.99).
            // Stretch it around a low sea level so coastlines, lowlands and
            // high ranges all exist in the same deterministic world.
            const f32 rawElevation = std::clamp(
                base * 0.68f + ridge * 0.32f + peaks * 0.12f, 0.f, 1.f);
            const f32 elevation =
                std::clamp((rawElevation - 0.34f) * 1.55f, 0.f, 1.f);

            const f32 latitude = static_cast<f32>(y) * invHeight;
            const f32 latTemperature = 1.f - std::abs(latitude * 2.f - 1.f);
            const f32 temperatureNoise = detail::fbm4(
                fx / 192.f - 101.f, fy / 192.f + 53.f, seed_ ^ 0x27D4EB2Fu);
            const f32 temperature = std::clamp(
                0.12f + 0.78f * latTemperature + 0.22f * (temperatureNoise - 0.5f) -
                    0.16f * elevation,
                0.f, 1.f);

            const f32 moistureNoise = detail::fbm4(
                fx / 128.f + 311.f, fy / 128.f + 277.f, seed_ ^ 0x5BD1E995u);
            const f32 rawMoisture = std::clamp(
                moistureNoise * 0.85f + 0.15f * (1.f - elevation) -
                    0.10f * std::max(0.f, temperature - 0.7f),
                0.f, 1.f);
            const f32 moisture =
                std::clamp((rawMoisture - 0.16f) * 1.55f, 0.f, 1.f);

            Tile& tile = chunk->at(lx, ly);
            f32 weightSum = 0.f;
            for (int b = 0; b < biomeCount; ++b) {
              const f32 affinity =
                  detail::biomeAffinity(b, elevation, moisture, temperature);
              tile.weights[static_cast<std::size_t>(b)] = affinity;
              weightSum += affinity;
            }

            int dominant = 0;
            f32 best = -1.f;
            for (int b = 0; b < biomeCount; ++b) {
              const f32 normalized =
                  tile.weights[static_cast<std::size_t>(b)] / weightSum;
              tile.weights[static_cast<std::size_t>(b)] = normalized;
              if (normalized > best) {
                best = normalized;
                dominant = b;
              }
            }

            tile.elevation = elevation;
            tile.moisture = moisture;
            tile.temperature = temperature;
            tile.terrain = static_cast<u8>(dominant);
            tile.resources = 0;
            tile.infrastructure = 0;
            tile.owner = -1;
            tile.control = 0.f;
            tile.culturalInfluence = 0.f;
          }
        }
        chunk->dirty = true;
      }
    }
  }

  unsigned seed() const { return seed_; }

 private:
  int w_ = 0;
  int h_ = 0;
  int cw_ = 0;
  int ch_ = 0;
  unsigned seed_ = 1;
  std::vector<Chunk> chunks_;
};

}  // namespace tf

#endif  // TERRAFORGE_CORE_WORLD_HPP
