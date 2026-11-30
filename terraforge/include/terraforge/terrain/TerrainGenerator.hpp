#ifndef TERRAFORGE_TERRAIN_TERRAINGENERATOR_HPP
#define TERRAFORGE_TERRAIN_TERRAINGENERATOR_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Erosion.hpp"
#include "Hydrology.hpp"
#include "Noise.hpp"
#include "Tectonics.hpp"
#include "terraforge/core/World.hpp"

namespace tf {

struct TerrainOptions {
  bool domainWarp = true;
  bool erosion = true;
  bool rivers = true;
  bool tectonics = true;
  f32 seaLevel = 0.18f;
  f32 riverThreshold = 0.55f;
  int dropletsPerChunk = 384;
};

class TerrainGenerator {
 public:
  void generate(World& world, unsigned seed, const TerrainOptions& opt = {});
};

namespace terrain::generator_detail {

inline void resetTerrainFields(World& world) {
  for (int cy = 0; cy < world.chunkRows(); ++cy) {
    for (int cx = 0; cx < world.chunkCols(); ++cx) {
      Chunk* chunk = world.chunkAt(cx, cy);
      if (chunk == nullptr) {
        continue;
      }
      for (Tile& tile : chunk->tiles) {
        tile.flow = 0.f;
        tile.river = 0;
        tile.plate = 0;
      }
    }
  }
}

inline void applyDomainWarpElevation(World& world, unsigned seed,
                                     f32 seaLevel) {
  const f32 pivot = 0.34f + (seaLevel - 0.18f) * 0.5f;
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        continue;
      }
      const noise::Vec2 warped = noise::domainWarp(
          static_cast<f32>(x), static_cast<f32>(y), seed, 28.f, 96.f);
      const f32 base =
          noise::fbm(warped.x / 96.f, warped.y / 96.f, seed, 5);
      const f32 ridge = noise::ridgedFbm(
          warped.x / 160.f + 17.f, warped.y / 160.f - 9.f,
          seed ^ 0xA5119E33u, 5);
      const f32 peaks = noise::smoothstep(0.72f, 0.98f, ridge);
      const f32 raw = std::clamp(base * 0.68f + ridge * 0.32f + peaks * 0.12f,
                                 0.f, 1.f);
      tile->elevation = std::clamp((raw - pivot) * 1.55f, 0.f, 1.f);
    }
  }
}

inline void recomputeBiomes(World& world) {
  constexpr int biomeCount = static_cast<int>(Biome::COUNT);
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        continue;
      }

      f32 sum = 0.f;
      for (int biome = 0; biome < biomeCount; ++biome) {
        const f32 affinity = detail::biomeAffinity(
            biome, tile->elevation, tile->moisture, tile->temperature);
        tile->weights[static_cast<std::size_t>(biome)] = affinity;
        sum += affinity;
      }
      if (sum <= 0.f) {
        sum = 1.f;
      }

      int dominant = 0;
      f32 best = -1.f;
      for (int biome = 0; biome < biomeCount; ++biome) {
        const f32 normalized =
            tile->weights[static_cast<std::size_t>(biome)] / sum;
        tile->weights[static_cast<std::size_t>(biome)] = normalized;
        if (normalized > best) {
          best = normalized;
          dominant = biome;
        }
      }

      tile->terrain = static_cast<u8>(dominant);
      tile->resources = 0;
      tile->infrastructure = 0;
      tile->owner = -1;
      tile->control = 0.f;
      tile->culturalInfluence = 0.f;
    }
  }

  for (int cy = 0; cy < world.chunkRows(); ++cy) {
    for (int cx = 0; cx < world.chunkCols(); ++cx) {
      Chunk* chunk = world.chunkAt(cx, cy);
      if (chunk != nullptr) {
        chunk->dirty = true;
      }
    }
  }
}

}  // namespace terrain::generator_detail

inline void TerrainGenerator::generate(World& world, unsigned seed,
                                       const TerrainOptions& opt) {
  // Start from the M0 field so moisture/temperature (including the latitude
  // gradient) and all-flag-off generation stay identical to World::generate.
  world.generate(seed);
  terrain::generator_detail::resetTerrainFields(world);

  if (opt.domainWarp) {
    terrain::generator_detail::applyDomainWarpElevation(world, seed,
                                                        opt.seaLevel);
  }
  if (opt.tectonics) {
    terrain::tectonics::apply(world, seed);
  }
  if (opt.erosion) {
    terrain::erosion::apply(world, seed, opt.dropletsPerChunk);
  }
  if (opt.rivers) {
    terrain::hydrology::Options hydro;
    hydro.seaLevel = opt.seaLevel;
    hydro.riverThreshold = opt.riverThreshold;
    terrain::hydrology::apply(world, hydro);
  }

  terrain::generator_detail::recomputeBiomes(world);
}

inline void generateTerrain(World& world, unsigned seed,
                            const TerrainOptions& opt = {}) {
  TerrainGenerator generator;
  generator.generate(world, seed, opt);
}

}  // namespace tf

#endif  // TERRAFORGE_TERRAIN_TERRAINGENERATOR_HPP
