#ifndef TERRAFORGE_TERRAIN_EROSION_HPP
#define TERRAFORGE_TERRAIN_EROSION_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "Noise.hpp"
#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"

namespace tf::terrain::erosion {

struct Options {
  int dropletsPerChunk = 384;
  int maxSteps = 48;
  f32 inertia = 0.35f;
  f32 capacityFactor = 4.f;
  f32 minCapacity = 0.01f;
  f32 erodeSpeed = 0.35f;
  f32 depositSpeed = 0.30f;
  f32 evaporate = 0.02f;
  f32 gravity = 4.f;
};

inline int dropletCount(const World& world, int dropletsPerChunk) noexcept {
  const int perChunk = std::max(0, dropletsPerChunk);
  const std::size_t chunks = world.chunkCount();
  if (chunks > static_cast<std::size_t>(2147483647 / std::max(1, perChunk))) {
    return 2147483647;
  }
  return static_cast<int>(chunks) * perChunk;
}

namespace detail {

struct Rng {
  u64 state = 1;

  explicit Rng(u64 seed) noexcept : state(seed) {}

  u64 next() noexcept {
    u64 z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }

  f32 unit() noexcept {
    return static_cast<f32>(next() >> 11) * (1.f / 9007199254740992.f);
  }
};

struct HeightSample {
  f32 height = 0.f;
  f32 gx = 0.f;
  f32 gy = 0.f;
  f32 fx = 0.f;
  f32 fy = 0.f;
  int ix = 0;
  int iy = 0;
};

inline f32 elevationAt(const World& world, int x, int y) noexcept {
  const int cx = std::clamp(x, 0, world.width() - 1);
  const int cy = std::clamp(y, 0, world.height() - 1);
  const Tile* tile = world.tileAt(cx, cy);
  return tile == nullptr ? 0.f : tile->elevation;
}

inline void addElevation(World& world, int x, int y, f32 delta) noexcept {
  const int cx = std::clamp(x, 0, world.width() - 1);
  const int cy = std::clamp(y, 0, world.height() - 1);
  Tile* tile = world.tileAt(cx, cy);
  if (tile != nullptr) {
    tile->elevation = std::clamp(tile->elevation + delta, 0.f, 1.f);
  }
}

inline HeightSample sampleHeightAndGradient(const World& world, f32 x,
                                            f32 y) noexcept {
  HeightSample sample;
  sample.ix = static_cast<int>(std::floor(x));
  sample.iy = static_cast<int>(std::floor(y));
  sample.fx = x - static_cast<f32>(sample.ix);
  sample.fy = y - static_cast<f32>(sample.iy);

  const f32 h00 = elevationAt(world, sample.ix, sample.iy);
  const f32 h10 = elevationAt(world, sample.ix + 1, sample.iy);
  const f32 h01 = elevationAt(world, sample.ix, sample.iy + 1);
  const f32 h11 = elevationAt(world, sample.ix + 1, sample.iy + 1);

  sample.height =
      noise::lerp(noise::lerp(h00, h10, sample.fx),
                  noise::lerp(h01, h11, sample.fx), sample.fy);
  sample.gx = (h10 - h00) * (1.f - sample.fy) + (h11 - h01) * sample.fy;
  sample.gy = (h01 - h00) * (1.f - sample.fx) + (h11 - h10) * sample.fx;
  return sample;
}

inline void addWeighted(World& world, const HeightSample& sample,
                        f32 amount) noexcept {
  if (amount == 0.f) {
    return;
  }
  const f32 w00 = (1.f - sample.fx) * (1.f - sample.fy);
  const f32 w10 = sample.fx * (1.f - sample.fy);
  const f32 w01 = (1.f - sample.fx) * sample.fy;
  const f32 w11 = sample.fx * sample.fy;
  addElevation(world, sample.ix, sample.iy, amount * w00);
  addElevation(world, sample.ix + 1, sample.iy, amount * w10);
  addElevation(world, sample.ix, sample.iy + 1, amount * w01);
  addElevation(world, sample.ix + 1, sample.iy + 1, amount * w11);
}

}  // namespace detail

// Deterministic droplet erosion: a droplet follows the bilinear downhill
// gradient, erodes the ground it leaves and deposits sediment when it climbs
// or when its capacity drops.  Droplet count scales with the chunk count.
inline void run(World& world, unsigned seed, const Options& opt) {
  const int w = world.width();
  const int h = world.height();
  const int droplets = dropletCount(world, opt.dropletsPerChunk);
  const int steps = std::max(1, opt.maxSteps);
  const f32 maxX = static_cast<f32>(w - 1);
  const f32 maxY = static_cast<f32>(h - 1);
  const u64 baseSeed = static_cast<u64>(seed) ^
                       (static_cast<u64>(0xA5119E33u) << 32);

  for (int droplet = 0; droplet < droplets; ++droplet) {
    detail::Rng rng(baseSeed +
                    static_cast<u64>(droplet) * 0xD1B54A32D192ED03ull);
    f32 posX = rng.unit() * maxX;
    f32 posY = rng.unit() * maxY;
    f32 dirX = 0.f;
    f32 dirY = 0.f;
    f32 speed = 1.f;
    f32 water = 1.f;
    f32 sediment = 0.f;

    for (int step = 0; step < steps; ++step) {
      const detail::HeightSample current =
          detail::sampleHeightAndGradient(world, posX, posY);

      dirX = dirX * opt.inertia - current.gx * (1.f - opt.inertia);
      dirY = dirY * opt.inertia - current.gy * (1.f - opt.inertia);
      const f32 lengthSquared = dirX * dirX + dirY * dirY;
      if (lengthSquared < 1e-8f) {
        const f32 angle = rng.unit() * 6.28318530718f;
        dirX = std::cos(angle);
        dirY = std::sin(angle);
      } else {
        const f32 invLength = 1.f / std::sqrt(lengthSquared);
        dirX *= invLength;
        dirY *= invLength;
      }

      const f32 nextX = posX + dirX;
      const f32 nextY = posY + dirY;
      if (nextX < 0.f || nextY < 0.f || nextX > maxX || nextY > maxY) {
        break;
      }

      const f32 nextHeight =
          detail::sampleHeightAndGradient(world, nextX, nextY).height;
      const f32 deltaHeight = nextHeight - current.height;
      const f32 capacity = std::max(
          opt.minCapacity, -deltaHeight * speed * water * opt.capacityFactor);

      if (sediment > capacity || deltaHeight > 0.f) {
        f32 deposit = deltaHeight > 0.f
                          ? std::min(deltaHeight, sediment)
                          : (sediment - capacity) * opt.depositSpeed;
        deposit = std::clamp(deposit, 0.f, sediment);
        if (deposit > 0.f) {
          detail::addWeighted(world, current, deposit);
          sediment -= deposit;
        }
      } else {
        f32 eroded = std::min((capacity - sediment) * opt.erodeSpeed,
                              -deltaHeight);
        eroded = std::clamp(eroded, 0.f, 0.05f);
        if (eroded > 0.f) {
          detail::addWeighted(world, current, -eroded);
          sediment += eroded;
        }
      }

      speed = std::sqrt(std::max(
          0.f, speed * speed - deltaHeight * opt.gravity));
      speed = std::clamp(speed, 0.f, 6.f);
      water *= (1.f - opt.evaporate);
      if (water < 0.01f) {
        break;
      }
      posX = nextX;
      posY = nextY;
    }
  }
}

inline void apply(World& world, unsigned seed,
                  int dropletsPerChunk = 384, int maxSteps = 48) {
  Options opt;
  opt.dropletsPerChunk = dropletsPerChunk;
  opt.maxSteps = maxSteps;
  run(world, seed, opt);
}

inline void applyWith(World& world, unsigned seed, const Options& opt) {
  run(world, seed, opt);
}

}  // namespace tf::terrain::erosion

#endif  // TERRAFORGE_TERRAIN_EROSION_HPP
