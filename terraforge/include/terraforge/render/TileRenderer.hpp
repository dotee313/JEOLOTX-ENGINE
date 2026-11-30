#ifndef TERRAFORGE_RENDER_TILERENDERER_HPP
#define TERRAFORGE_RENDER_TILERENDERER_HPP

// Deterministic CPU tile renderer for TerraForge Milestone 2.
// One framebuffer pixel represents one world tile; callers may upscale.
// The optional isometric path projects tiles into a larger framebuffer.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/render/BitmapFont.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/IsoProjector.hpp"
#include "terraforge/render/Lighting.hpp"
#include "terraforge/render/Particles.hpp"
#include "terraforge/render/PostFX.hpp"
#include "terraforge/render/WaterAnimation.hpp"

namespace tf {

struct ViewOptions {
  bool grid = false;
  bool rivers = true;
  bool shading = true;
  bool plates = false;

  // M2 visual options. Defaults keep every M0/M1 call site unchanged.
  f32 time = 0.25f;  // sun/animation phase 0..1
  bool postFx = true;
  bool particles = false;
  bool mode25d = false;
};

namespace tile_render_detail {

inline constexpr f32 kTwoPi = 6.28318530718f;

// Deterministic sun for a normalised day phase: horizon at 0.25/0.75,
// overhead at 0.5, below the horizon afterwards.
inline SunState sunFromTime(f32 time) noexcept {
  const f32 phase = time - std::floor(time);
  SunState sun;
  sun.phase = phase;
  sun.altitude = std::sin((phase - 0.25f) * kTwoPi);
  sun.azimuth = 0.7f + (phase - 0.25f) * kTwoPi;
  return sun;
}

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

    // One sun state drives hillshade, time-of-day tint and post grading.
    const SunState sun = tr::sunFromTime(opt.time);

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
          // Shoreline foam is a function of distance to land and phase.
          const f32 shoreDistance =
              neighbours.land > 0
                  ? std::max(0.f,
                             1.f - 0.25f * static_cast<f32>(neighbours.land))
                  : 3.f;
          color = WaterAnimation::coastalFoam(color, shoreDistance, opt.time);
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
          color = WaterAnimation::riverColor(color, flow, opt.time);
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
          // Height-derived normals, baked valley occlusion and a sun that moves
          // with opt.time; water surfaces stay calm rather than embossed.
          const f32 shade = Lighting::hillshade(world, x, y, sun) *
                            Lighting::ambientOcclusion(world, x, y);
          const f32 strength = elevation < tr::kSeaLevel ? 0.35f : 1.f;
          color = tr::mixColor(color, tr::scaleColor(color, shade), strength);
          color = Lighting::timeOfDayTint(color, sun);
        }

        fb.set(x, y, color);
      }
    }

    if (opt.grid) {
      for (int x = 0; x < width; ++x) fb.set(x, 0, kGridColor);
      for (int y = 0; y < height; ++y) fb.set(0, y, kGridColor);
    }

    if (opt.postFx) {
      const std::vector<u32> source = fb.pixels();
      for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
          const std::size_t index = static_cast<std::size_t>(y) *
                                        static_cast<std::size_t>(width) +
                                    static_cast<std::size_t>(x);
          fb.set(x, y, PostFX::grade(source[index], sun));
        }
      }
      PostFX::vignette(fb, 0.30f);
      PostFX::bloom(fb, 190u, 0.20f);
    }
    return fb;
  }

  // Isometric beauty pass. Tiles are sorted by elevation so the highest ones
  // are painted last; every write goes through Framebuffer::set/rect.
  Framebuffer renderIso(const World& world, const ViewOptions& opt = {}) const {
    namespace tr = tile_render_detail;

    const int worldW = std::max(0, world.width());
    const int worldH = std::max(0, world.height());
    if (worldW <= 0 || worldH <= 0) return Framebuffer(0, 0);

    constexpr f32 kTileW = 8.f;
    constexpr f32 kTileH = 4.f;
    constexpr f32 kHeightScale = 6.f;
    constexpr int kMargin = 16;

    const int originX =
        kMargin + static_cast<int>(std::lround((worldH - 1) * kTileW * 0.5f));
    const int originY = kMargin + static_cast<int>(std::ceil(kHeightScale));
    const int spanX = std::max(0, worldW + worldH - 2);
    const int frameW = 2 * kMargin + spanX * 4 + 1;
    const int frameH = 2 * kMargin +
                       static_cast<int>(std::ceil(kHeightScale)) + spanX * 2 +
                       24;

    Framebuffer fb(frameW, frameH);
    fb.clear(tr::packRgb(12.f, 20.f, 30.f));

    // Reuse the graded top-down colours so both modes share one palette.
    const Framebuffer native = render(world, opt);
    const std::vector<u32>& nativePixels = native.pixels();

    struct DrawItem {
      f32 elevation;
      int x;
      int y;
    };
    std::vector<DrawItem> items;
    items.reserve(static_cast<std::size_t>(worldW) *
                  static_cast<std::size_t>(worldH));
    for (int y = 0; y < worldH; ++y) {
      for (int x = 0; x < worldW; ++x) {
        const Tile* tile = world.tileAt(x, y);
        if (tile == nullptr) continue;
        items.push_back({std::clamp(tile->elevation, 0.f, 1.f), x, y});
      }
    }
    std::sort(items.begin(), items.end(),
              [](const DrawItem& a, const DrawItem& b) {
                if (a.elevation != b.elevation) return a.elevation < b.elevation;
                if (a.x + a.y != b.x + b.y) return a.x + a.y < b.x + b.y;
                return a.x < b.x;
              });

    const IsoProjector iso(originX, originY, kTileW, kTileH, kHeightScale);
    for (const DrawItem& item : items) {
      const std::size_t index = static_cast<std::size_t>(item.y) *
                                    static_cast<std::size_t>(worldW) +
                                static_cast<std::size_t>(item.x);
      if (index >= nativePixels.size()) continue;
      const u32 color = nativePixels[index];
      const Vec2i p = iso.project(item.x, item.y, item.elevation);

      // Short vertical skirt gives each tile a raised silhouette.
      const int skirt =
          static_cast<int>(std::lround(item.elevation * kHeightScale));
      fb.rect(p.x - 3, p.y + 2, 7, skirt, tr::scaleColor(color, 0.58f));

      // Upper face: a 9x5 isometric diamond.
      for (int dy = -2; dy <= 2; ++dy) {
        const int half = 4 - 2 * std::abs(dy);
        fb.rect(p.x - half, p.y + dy, half * 2 + 1, 1, color);
      }
      fb.rect(p.x - 1, p.y - 2, 3, 1, tr::scaleColor(color, 1.16f));
    }

    if (opt.particles) {
      ParticleSystem particles;
      const unsigned seed = world.seed();
      for (int i = 0; i < 24; ++i) {
        const f32 px = kMargin + tr::hashUnit(i, 7, seed) *
                                     static_cast<f32>(frameW - 2 * kMargin);
        const f32 py = kMargin + tr::hashUnit(i, 11, seed ^ 0xA5A5A5A5u) *
                                     static_cast<f32>(frameH - 2 * kMargin - 24);
        particles.spawn(static_cast<u8>(i % 5), px, py, 1.f, -1.f, 1000.f,
                        seed + static_cast<unsigned>(i));
      }
      particles.update(std::clamp(opt.time, 0.f, 1.f) * 0.5f);

      const u32 particleColor = tr::packRgb(255.f, 232.f, 150.f);
      for (const Particle& particle : particles.all()) {
        const int px = static_cast<int>(std::lround(particle.x));
        const int py = static_cast<int>(std::lround(particle.y));
        fb.rect(px, py, 2, 2, particleColor);
      }

      const std::string hud =
          "TF 25D P" + std::to_string(opt.time).substr(0, 4);
      const std::string count = "PT " + std::to_string(particles.size());
      fb.rect(0, frameH - 22, 240, 22, tr::packRgb(10.f, 16.f, 24.f));
      BitmapFont::drawText(fb, 4, frameH - 18, hud,
                           tr::packRgb(255.f, 220.f, 150.f), 2);
      BitmapFont::drawText(fb, 4, frameH - 8, count,
                           tr::packRgb(180.f, 230.f, 255.f), 1);
    }
    return fb;
  }
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_TILERENDERER_HPP
