#ifndef TERRAFORGE_TERRAIN_TECTONICS_HPP
#define TERRAFORGE_TERRAIN_TECTONICS_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Noise.hpp"
#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"

namespace tf::terrain::tectonics {

// Plate sites live on a jittered lattice with roughly one site per 96 tiles.
constexpr f32 kPlateSpacing = 96.f;
constexpr f32 kJitter = 34.f;
constexpr f32 kBoundaryWidth = 14.f;

struct Site {
  f32 x = 0.f;
  f32 y = 0.f;
  u8 id = 1;
};

struct PlateSample {
  u8 plate = 1;
  f32 boundary = 0.f;  // 1 at an equidistant plate edge, 0 well inside a plate
  f32 ridge = 0.f;     // continuous mountain-chain intensity along boundaries
  f32 rift = 0.f;      // divergent-boundary lowland intensity
};

class PlateField {
 public:
  PlateField() = default;
  PlateField(int width, int height, unsigned seed) { build(width, height, seed); }

  void build(int width, int height, unsigned seed) {
    seed_ = seed;
    cols_ = std::max(2, (width + static_cast<int>(kPlateSpacing) - 1) /
                                static_cast<int>(kPlateSpacing) +
                            2);
    rows_ = std::max(2, (height + static_cast<int>(kPlateSpacing) - 1) /
                                static_cast<int>(kPlateSpacing) +
                            2);
    sites_.clear();
    sites_.reserve(static_cast<std::size_t>(cols_) *
                   static_cast<std::size_t>(rows_));

    for (int gy = -1; gy < rows_ - 1; ++gy) {
      for (int gx = -1; gx < cols_ - 1; ++gx) {
        const u32 h = noise::hash2i(gx, gy, seed_);
        const f32 jitterX =
            (noise::unitFromHash(h) - 0.5f) * 2.f * kJitter;
        const f32 jitterY =
            (noise::unitFromHash(noise::hash2i(gx, gy, seed_ ^ 0xA5119E33u)) -
             0.5f) *
            2.f * kJitter;
        const u8 id = static_cast<u8>(1 + (sites_.size() % 255u));
        sites_.push_back(Site{static_cast<f32>(gx) * kPlateSpacing + jitterX,
                              static_cast<f32>(gy) * kPlateSpacing + jitterY,
                              id});
      }
    }
  }

  int siteCount() const noexcept { return static_cast<int>(sites_.size()); }
  int cols() const noexcept { return cols_; }
  int rows() const noexcept { return rows_; }
  unsigned seed() const noexcept { return seed_; }

  PlateSample sample(f32 x, f32 y) const noexcept {
    if (sites_.empty()) {
      return PlateSample{};
    }

    const int cellX = static_cast<int>(std::floor(x / kPlateSpacing));
    const int cellY = static_cast<int>(std::floor(y / kPlateSpacing));
    f32 best = 0.f;
    f32 second = 0.f;
    u8 bestId = 1;
    bool haveBest = false;

    for (int gy = cellY - 1; gy <= cellY + 1; ++gy) {
      if (gy < -1 || gy > rows_ - 2) {
        continue;
      }
      for (int gx = cellX - 1; gx <= cellX + 1; ++gx) {
        if (gx < -1 || gx > cols_ - 2) {
          continue;
        }
        const Site& site =
            sites_[static_cast<std::size_t>(gy + 1) * static_cast<std::size_t>(cols_) +
                   static_cast<std::size_t>(gx + 1)];
        const f32 dx = x - site.x;
        const f32 dy = y - site.y;
        const f32 d2 = dx * dx + dy * dy;
        if (!haveBest || d2 < best) {
          second = best;
          best = d2;
          bestId = site.id;
          haveBest = true;
        } else if (d2 < second) {
          second = d2;
        }
      }
    }

    if (!haveBest) {
      return PlateSample{};
    }
    if (second == 0.f) {
      second = best;
    }

    const f32 d1 = std::sqrt(best);
    const f32 d2 = std::sqrt(second);
    const f32 edgeDistance = d2 - d1;
    const f32 boundary =
        1.f - noise::smoothstep(0.f, kBoundaryWidth, edgeDistance);

    // Ridge chains follow the continuous Voronoi edges; low-frequency noise
    // only modulates their height so the chains never break into blobs.
    const f32 along =
        noise::ridgedMultifractal(x / 160.f + 17.f, y / 160.f - 9.f,
                                   seed_ ^ 0xC2B2AE35u, 4);
    const f32 crest = noise::smoothstep(0.3f, 0.8f, along);
    const f32 ridge = boundary * (0.55f + 0.45f * crest);
    const f32 rift = boundary * (0.30f * (1.f - crest));
    return PlateSample{bestId, boundary, ridge, rift};
  }

  f32 ridgeAt(f32 x, f32 y) const noexcept { return sample(x, y).ridge; }

 private:
  std::vector<Site> sites_;
  int cols_ = 0;
  int rows_ = 0;
  unsigned seed_ = 1;
};

inline PlateField buildPlateField(int width, int height, unsigned seed) {
  return PlateField(width, height, seed);
}

inline PlateSample samplePlate(const PlateField& field, f32 x, f32 y) noexcept {
  return field.sample(x, y);
}

inline f32 ridgeFactor(const PlateField& field, f32 x, f32 y) noexcept {
  return field.sample(x, y).ridge;
}

inline f32 ridgeFactor(f32 x, f32 y, int width, int height,
                       unsigned seed) noexcept {
  return PlateField(width, height, seed).sample(x, y).ridge;
}

inline void apply(World& world, unsigned seed) {
  const PlateField field(world.width(), world.height(), seed);
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        continue;
      }
      const PlateSample plate = field.sample(static_cast<f32>(x),
                                              static_cast<f32>(y));
      tile->plate = plate.plate;
      tile->elevation =
          std::clamp(tile->elevation + plate.ridge * 0.085f -
                         plate.rift * 0.025f,
                     0.f, 1.f);
    }
  }
}

inline void assignPlates(World& world, unsigned seed) {
  const PlateField field(world.width(), world.height(), seed);
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      Tile* tile = world.tileAt(x, y);
      if (tile != nullptr) {
        tile->plate = field.sample(static_cast<f32>(x),
                                   static_cast<f32>(y)).plate;
      }
    }
  }
}

}  // namespace tf::terrain::tectonics

#endif  // TERRAFORGE_TERRAIN_TECTONICS_HPP
