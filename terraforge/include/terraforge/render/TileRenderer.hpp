#ifndef TERRAFORGE_RENDER_TILERENDERER_HPP
#define TERRAFORGE_RENDER_TILERENDERER_HPP

// Deterministic CPU tile renderer for TerraForge Milestone 1.
// One framebuffer pixel represents one world tile; callers may upscale.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/render/Framebuffer.hpp"

namespace tf {

struct ViewOptions {
  bool grid = false;
  bool rivers = true;
  bool shading = true;
  bool plates = false;
};

namespace tile_render_detail {

// The M1 terrain fields may arrive alongside TerrainGenerator. The renderer
// still compiles against the M0 Tile layout and treats them as absent.
template <class T>
concept HasFlowField = requires(const T& t) { t.flow; };
template <class T>
concept HasRiverField = requires(const T& t) { t.river; };
template <class T>
concept HasPlateField = requires(const T& t) { t.plate; };

inline f32 flowOf(const Tile& tile) noexcept {
  if constexpr (HasFlowField<Tile>) {
    return std::clamp(static_cast<f32>(tile.flow), 0.f, 1.f);
  } else {
    (void)tile;
    return 0.f;
  }
}

inline u8 riverOf(const Tile& tile) noexcept {
  if constexpr (HasRiverField<Tile>) {
    return tile.river;
  } else {
    (void)tile;
    return 0u;
  }
}

inline u8 plateOf(const Tile& tile) noexcept {
  if constexpr (HasPlateField<Tile>) {
    return tile.plate;
  } else {
    (void)tile;
    return 0u;
  }
}

inline bool hasRiverBit(const Tile& tile) noexcept {
  return (static_cast<unsigned>(riverOf(tile)) & 1u) != 0u;
}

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

inline u32 scaleColor(u32 color, f32 factor) noexcept {
  const auto c = channels(color);
  return packRgb(c[0] * factor, c[1] * factor, c[2] * factor);
}

inline f32 smooth01(f32 edge0, f32 edge1, f32 x) noexcept {
  const f32 t = std::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

inline u32 hash2i(int x, int y, unsigned seed) noexcept {
  u32 h = static_cast<u32>(x) * 0x45D9F3B9u;
  h ^= static_cast<u32>(y) * 0x27D4EB2Fu + 0x165667B1u;
  h ^= static_cast<u32>(seed) * 0x9E3779B9u;
  h ^= h >> 16;
  h *= 0x7FEB352Du;
  h ^= h >> 15;
  h *= 0x846CA68Bu;
  h ^= h >> 16;
  return h;
}

inline f32 hashUnit(int x, int y, unsigned seed) noexcept {
  return static_cast<f32>(hash2i(x, y, seed) & 0x00FFFFFFu) /
         static_cast<f32>(0x01000000u);
}

// Palette order matches tf::Biome: Ocean, Beach, Grass, Forest, Desert,
// Mountain, Snow, Wetland.
inline const std::array<u32, 8> kPalette = {
    packRgb(18.f, 48.f, 92.f),    packRgb(214.f, 196.f, 150.f),
    packRgb(104.f, 152.f, 86.f),  packRgb(46.f, 94.f, 56.f),
    packRgb(210.f, 182.f, 120.f), packRgb(118.f, 106.f, 96.f),
    packRgb(232.f, 238.f, 244.f), packRgb(30.f, 90.f, 88.f),
};

static_assert(kPalette.size() == static_cast<std::size_t>(Biome::COUNT));

inline f32 weightOf(const Tile& tile, std::size_t index) noexcept {
  return index < std::size(tile.weights) ? tile.weights[index] : 0.f;
}

constexpr f32 kSeaLevel = 0.18f;

inline const Tile* clampedTile(const World& world, int x, int y) noexcept {
  if (world.width() <= 0 || world.height() <= 0) return nullptr;
  const int cx = std::clamp(x, 0, world.width() - 1);
  const int cy = std::clamp(y, 0, world.height() - 1);
  return world.tileAt(cx, cy);
}

inline f32 heightAt(const World& world, int x, int y) noexcept {
  const Tile* tile = clampedTile(world, x, y);
  return tile == nullptr ? 0.f : std::clamp(tile->elevation, 0.f, 1.f);
}

// Continuous blend of every biome weight; no dominant-biome quantisation.
inline u32 blendedBiomeColor(const Tile& tile) noexcept {
  f32 r = 0.f, g = 0.f, b = 0.f, sum = 0.f;
  for (std::size_t i = 0; i < kPalette.size(); ++i) {
    const f32 w = std::max(0.f, weightOf(tile, i));
    const auto c = channels(kPalette[i]);
    r += c[0] * w;
    g += c[1] * w;
    b += c[2] * w;
    sum += w;
  }
  if (sum <= 0.f) return kPalette[static_cast<std::size_t>(Biome::Grass)];
  return packRgb(r / sum, g / sum, b / sum);
}

struct NeighbourInfo {
  f32 left = 0.f;
  f32 right = 0.f;
  f32 up = 0.f;
  f32 down = 0.f;
  int water = 0;
  int land = 0;
  int rivers = 0;
  u8 leftPlate = 0;
  u8 rightPlate = 0;
  u8 upPlate = 0;
  u8 downPlate = 0;
};

inline NeighbourInfo sampleNeighbours(const World& world, const Tile& center,
                                      int x, int y) noexcept {
  NeighbourInfo info;
  const auto consider = [&](int nx, int ny, f32& heightSlot, u8& plateSlot) {
    if (nx < 0 || ny < 0 || nx >= world.width() || ny >= world.height()) {
      // Edge tiles reuse the center height: no artificial cliff at the border.
      heightSlot = std::clamp(center.elevation, 0.f, 1.f);
      plateSlot = plateOf(center);
      return;
    }
    const Tile* neighbour = world.tileAt(nx, ny);
    if (neighbour == nullptr) {
      heightSlot = std::clamp(center.elevation, 0.f, 1.f);
      plateSlot = plateOf(center);
      return;
    }
    heightSlot = std::clamp(neighbour->elevation, 0.f, 1.f);
    plateSlot = plateOf(*neighbour);
    if (neighbour->elevation < kSeaLevel) {
      ++info.water;
    } else {
      ++info.land;
    }
    if (hasRiverBit(*neighbour)) ++info.rivers;
  };
  consider(x - 1, y, info.left, info.leftPlate);
  consider(x + 1, y, info.right, info.rightPlate);
  consider(x, y - 1, info.up, info.upPlate);
  consider(x, y + 1, info.down, info.downPlate);
  return info;
}

}  // namespace tile_render_detail

class TileRenderer {
 public:
  Framebuffer render(const World& world, const ViewOptions& opt = {}) const {
    namespace tr = tile_render_detail;

    const int width = std::max(0, world.width());
    const int height = std::max(0, world.height());
    Framebuffer fb(width, height);
    const unsigned seed = world.seed();

    const u32 kShallowWater = tr::packRgb(72.f, 142.f, 182.f);
    const u32 kWetSand = tr::packRgb(154.f, 138.f, 108.f);
    const u32 kRiverWater = tr::packRgb(62.f, 158.f, 194.f);
    const u32 kFoam = tr::packRgb(196.f, 230.f, 238.f);
    const u32 kPlateTint = tr::packRgb(240.f, 104.f, 74.f);
    const u32 kGridColor = tr::packRgb(38.f, 42.f, 46.f);

    // Normalised low-angle sunlight from the north-west (screen coordinates).
    constexpr f32 kSunX = -0.72f;
    constexpr f32 kSunY = -0.55f;
    constexpr f32 kSunZ = 0.42f;
    const f32 kSunInvLen =
        1.f / std::sqrt(kSunX * kSunX + kSunY * kSunY + kSunZ * kSunZ);

    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const Tile* tilePtr = world.tileAt(x, y);
        if (tilePtr == nullptr) {
          fb.set(x, y, tr::kPalette[static_cast<std::size_t>(Biome::Ocean)]);
          continue;
        }
        const Tile& tile = *tilePtr;
        const tr::NeighbourInfo neighbours =
            tr::sampleNeighbours(world, tile, x, y);
        const f32 elevation = std::clamp(tile.elevation, 0.f, 1.f);
        const f32 moisture = std::clamp(tile.moisture, 0.f, 1.f);
        const f32 temperature = std::clamp(tile.temperature, 0.f, 1.f);

        u32 color = tr::blendedBiomeColor(tile);
        color = tr::scaleColor(color, 0.92f + 0.12f * elevation +
                                           0.03f * (moisture - 0.5f));

        // Forest weight drives canopy density; a stable hash adds dapple.
        const f32 forest = std::clamp(
            tr::weightOf(tile, static_cast<std::size_t>(Biome::Forest)), 0.f,
            1.f);
        if (forest > 0.f) {
          const f32 dapple = tr::hashUnit(x, y, seed ^ 0x5BD1E995u) - 0.5f;
          const f32 canopy = 1.f - 0.34f * forest + 0.14f * dapple * forest;
          color = tr::scaleColor(color, canopy);
        }

        // Scree follows the elevation gradient; snow blends above the snowline.
        const f32 dx = neighbours.right - neighbours.left;
        const f32 dy = neighbours.down - neighbours.up;
        const f32 slope = std::sqrt(dx * dx + dy * dy);
        const f32 rough = tr::smooth01(0.01f, 0.22f, slope);
        const f32 snowline = 0.82f + 0.05f * (temperature - 0.5f);
        const f32 snow = tr::smooth01(snowline, snowline + 0.12f, elevation);
        const f32 scree = tr::smooth01(0.58f, 0.86f, elevation) * rough *
                          (1.f - snow) * 0.38f;
        color = tr::mixColor(
            color, tr::kPalette[static_cast<std::size_t>(Biome::Mountain)],
            scree);
        color = tr::mixColor(
            color, tr::kPalette[static_cast<std::size_t>(Biome::Snow)],
            snow * 0.92f);

        // Coastlines: shallow water near land, wet sand just above sea level.
        if (elevation < tr::kSeaLevel) {
          const f32 shallow = std::min(1.f, neighbours.land * 0.5f);
          color = tr::mixColor(
              color, kShallowWater,
              shallow * (0.58f + 0.18f * (1.f - elevation)));
        } else {
          const f32 sandBand = tr::smooth01(0.16f, 0.21f, elevation) *
                               (1.f - tr::smooth01(0.24f, 0.32f, elevation));
          const f32 wet =
              sandBand * std::min(1.f, static_cast<f32>(neighbours.water));
          color = tr::mixColor(color, kWetSand, 0.58f * wet);
        }

        // River banks are darker; river tiles themselves get cyan water and
        // flow-proportional foam.
        const bool onRiver = tr::hasRiverBit(tile);
        if (!onRiver && neighbours.rivers > 0) {
          const f32 bank = std::min(3, neighbours.rivers) / 3.f;
          color = tr::scaleColor(color, 1.f - 0.16f * bank);
        }
        if (opt.rivers && onRiver) {
          const f32 flow = tr::flowOf(tile);
          const f32 ripple = tr::hashUnit(x, y, seed ^ 0x27D4EB2Fu) - 0.5f;
          color = tr::mixColor(color, kRiverWater, 0.74f + 0.24f * flow);
          const f32 foam = std::clamp(flow * 1.3f, 0.f, 1.f) *
                           (0.72f + 0.28f * (ripple + 0.5f));
          color = tr::mixColor(color, kFoam, 0.42f * foam);
        }

        if (opt.plates) {
          const u8 plate = tr::plateOf(tile);
          const bool boundary = neighbours.leftPlate != plate ||
                                neighbours.rightPlate != plate ||
                                neighbours.upPlate != plate ||
                                neighbours.downPlate != plate;
          if (boundary) color = tr::mixColor(color, kPlateTint, 0.60f);
        }

        if (opt.shading) {
          // Central-difference surface normal; low sun angle gives long shadows.
          const f32 nx = -dx * 4.5f;
          const f32 ny = -dy * 4.5f;
          const f32 invLen = 1.f / std::sqrt(nx * nx + ny * ny + 1.f);
          const f32 lambert = std::max(
              0.f, (nx * kSunX + ny * kSunY + kSunZ) * invLen * kSunInvLen);
          const f32 light = std::clamp(0.30f + 1.15f * lambert, 0.42f, 1.28f);
          const f32 neighbourMean =
              (neighbours.left + neighbours.right + neighbours.up +
               neighbours.down) *
              0.25f;
          const f32 valley = tr::smooth01(0.f, 0.22f, neighbourMean - elevation);
          const f32 ao = 1.f - 0.28f * valley;
          const f32 shade = light * ao;
          // Keep water surfaces calm rather than heavily embossed.
          const f32 strength = elevation < tr::kSeaLevel ? 0.35f : 1.f;
          color = tr::mixColor(color, tr::scaleColor(color, shade), strength);
        }

        fb.set(x, y, color);
      }
    }

    if (opt.grid) {
      for (int x = 0; x < width; ++x) fb.set(x, 0, kGridColor);
      for (int y = 0; y < height; ++y) fb.set(0, y, kGridColor);
    }
    return fb;
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_TILERENDERER_HPP
