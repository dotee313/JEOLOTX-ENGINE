#ifndef TERRAFORGE_CORE_TILE_HPP
#define TERRAFORGE_CORE_TILE_HPP

#include <array>
#include <cstdint>

#include "Types.hpp"

namespace tf {

enum class Biome : u8 {
  Ocean = 0,
  Beach,
  Grass,
  Forest,
  Desert,
  Mountain,
  Snow,
  Wetland,
  COUNT
};

struct Tile {
  f32 elevation = 0.f;
  f32 moisture = 0.f;
  f32 temperature = 0.f;

  std::array<f32, static_cast<u8>(Biome::COUNT)> weights{};

  u8 terrain = 0;
  u32 resources = 0;       // bit flags for future minerals/fertility/water access
  u16 infrastructure = 0;  // bit flags roads/walls/buildings/ruins

  int owner = -1;
  f32 control = 0.f;  // 0..1
  f32 culturalInfluence = 0.f;

  f32 flow = 0.f;   // normalized accumulated flow 0..1
  u8 river = 0;     // bit flags: 1 = river channel
  u8 plate = 0;     // tectonic plate id
};

}  // namespace tf

#endif  // TERRAFORGE_CORE_TILE_HPP
