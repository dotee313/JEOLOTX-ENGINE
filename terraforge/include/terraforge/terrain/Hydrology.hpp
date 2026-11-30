#ifndef TERRAFORGE_TERRAIN_HYDROLOGY_HPP
#define TERRAFORGE_TERRAIN_HYDROLOGY_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <vector>

#include "Noise.hpp"
#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"

namespace tf::terrain::hydrology {

constexpr u8 kRiverBit = 1;
constexpr u8 kLakeBit = 2;  // a local sink holding accumulated water

struct Options {
  f32 seaLevel = 0.18f;
  f32 riverThreshold = 0.55f;
  f32 carveStrength = 0.012f;
};

struct Stats {
  f32 maxFlow = 0.f;
  int riverTiles = 0;
  int lakeTiles = 0;
};

// D8 accumulation over the whole world, processed strictly from high to low
// elevation.  Rivers are marked after a light valley-carving pass so that the
// final flags always agree with the final elevation field.
inline Stats apply(World& world, const Options& opt) {
  const int w = world.width();
  const int h = world.height();
  const std::size_t count = static_cast<std::size_t>(w) *
                            static_cast<std::size_t>(h);
  std::vector<f32> elevation(count, 0.f);
  std::vector<f32> flow(count, 1.f);
  std::vector<u8> sink(count, 0);
  std::vector<int> order(count, 0);

  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const std::size_t index = static_cast<std::size_t>(y) * w + x;
      Tile* tile = world.tileAt(x, y);
      elevation[index] = tile == nullptr ? 0.f : tile->elevation;
      order[index] = static_cast<int>(index);
      if (tile != nullptr) {
        tile->flow = 0.f;
        tile->river = 0;
      }
    }
  }

  const auto resort = [&]() {
    std::sort(order.begin(), order.end(), [&](int a, int b) {
      if (elevation[static_cast<std::size_t>(a)] !=
          elevation[static_cast<std::size_t>(b)]) {
        return elevation[static_cast<std::size_t>(a)] >
               elevation[static_cast<std::size_t>(b)];
      }
      return a < b;
    });
  };

  const auto forEachNeighbour = [&](int index, auto&& visitor) {
    const int x = index % w;
    const int y = index / w;
    for (int dy = -1; dy <= 1; ++dy) {
      const int ny = y + dy;
      if (ny < 0 || ny >= h) {
        continue;
      }
      for (int dx = -1; dx <= 1; ++dx) {
        if (dx == 0 && dy == 0) {
          continue;
        }
        const int nx = x + dx;
        if (nx < 0 || nx >= w) {
          continue;
        }
        visitor(static_cast<int>(static_cast<std::size_t>(ny) * w + nx));
      }
    }
  };

  const auto accumulate = [&]() {
    std::fill(flow.begin(), flow.end(), 1.f);
    std::fill(sink.begin(), sink.end(), u8{0});
    f32 maximum = 1.f;
    for (const int index : order) {
      const std::size_t i = static_cast<std::size_t>(index);
      f32 lowest = elevation[i];
      int downstream = -1;
      forEachNeighbour(index, [&](int neighbour) {
        const f32 candidate = elevation[static_cast<std::size_t>(neighbour)];
        if (candidate < lowest - 1e-7f) {
          lowest = candidate;
          downstream = neighbour;
        }
      });
      if (downstream >= 0) {
        flow[static_cast<std::size_t>(downstream)] += flow[i];
      } else {
        sink[i] = 1;
      }
      maximum = std::max(maximum, flow[i]);
    }
    return maximum;
  };

  resort();
  const f32 preliminaryMax = accumulate();
  const f32 preliminaryDenominator = std::log1p(preliminaryMax);
  std::vector<f32> carve(count, 0.f);

  for (std::size_t i = 0; i < count; ++i) {
    const f32 normalized =
        std::log1p(flow[i]) / preliminaryDenominator;
    if (elevation[i] <= opt.seaLevel ||
        normalized < opt.riverThreshold * 0.5f) {
      continue;
    }

    f32 lowest = elevation[i];
    forEachNeighbour(static_cast<int>(i), [&](int neighbour) {
      lowest = std::min(lowest, elevation[static_cast<std::size_t>(neighbour)]);
    });
    if (lowest >= elevation[i] - 1e-6f) {
      continue;  // a sink cannot be carved into a deeper sink
    }

    f32 amount = opt.carveStrength *
                 noise::smoothstep(opt.riverThreshold * 0.5f, 1.f, normalized);
    // Keep at least part of the local slope so the channel still drains.
    amount = std::min(amount, (elevation[i] - lowest) * 0.45f);
    amount = std::min(amount, elevation[i] - opt.seaLevel);
    if (amount > 0.f) {
      carve[i] = amount;
    }
  }
  for (std::size_t i = 0; i < count; ++i) {
    elevation[i] -= carve[i];
  }

  resort();
  const f32 maximum = accumulate();
  const f32 denominator = std::log1p(std::max(1.f, maximum));

  Stats stats;
  stats.maxFlow = maximum;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      std::size_t index = static_cast<std::size_t>(y) * w + x;
      Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        continue;
      }
      tile->elevation = elevation[index];
      tile->flow = std::clamp(std::log1p(flow[index]) / denominator,
                              0.f, 1.f);
      u8 flags = 0;
      if (tile->flow >= opt.riverThreshold) {
        flags |= kRiverBit;
        ++stats.riverTiles;
      }
      if (sink[index] && flow[index] >= 2.f) {
        flags |= kLakeBit;
        ++stats.lakeTiles;
      }
      tile->river = flags;
    }
  }
  return stats;
}

inline Stats apply(World& world, f32 seaLevel = 0.18f,
                   f32 riverThreshold = 0.55f) {
  Options opt;
  opt.seaLevel = seaLevel;
  opt.riverThreshold = riverThreshold;
  return apply(world, opt);
}

inline Stats apply(World& world, unsigned /*seed*/, f32 seaLevel,
                   f32 riverThreshold) {
  return apply(world, seaLevel, riverThreshold);
}

inline Stats applyWith(World& world, const Options& opt) {
  return apply(world, opt);
}

}  // namespace tf::terrain::hydrology

#endif  // TERRAFORGE_TERRAIN_HYDROLOGY_HPP
