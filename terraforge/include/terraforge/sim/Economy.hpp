#ifndef TERRAFORGE_SIM_ECONOMY_HPP
#define TERRAFORGE_SIM_ECONOMY_HPP

#include <algorithm>
#include <array>
#include <cmath>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/sim/Settlement.hpp"

namespace tf {
namespace sim_detail {

// Tile::resources / Tile::infrastructure bit meanings used by the economy.
inline constexpr u32 RES_FERTILE = 1u << 0;
inline constexpr u32 RES_STONE = 1u << 1;
inline constexpr u32 RES_IRON = 1u << 2;
inline constexpr u32 RES_WATER = 1u << 3;
inline constexpr u32 RES_LUXURY = 1u << 4;

inline constexpr u16 INFRA_ROAD = 1u << 0;
inline constexpr u16 INFRA_WALLS = 1u << 1;
inline constexpr u16 INFRA_MARKET = 1u << 2;

inline constexpr f32 FOOD_PER_CAPITA = 0.12f;  // food units per person per day

}  // namespace sim_detail

class Economy {
 public:
  // Per-day production drawn from the 3x3 neighbourhood of a settlement.
  // Continuous biome weights are used directly, so mixed tiles contribute
  // proportionally instead of snapping to a single dominant biome.
  static std::array<f32, RESOURCE_COUNT> production(const World& w,
                                                    const Settlement& s) {
    std::array<f32, RESOURCE_COUNT> out{};
    if (w.width() <= 0 || w.height() <= 0) {
      return out;
    }

    const int cx = static_cast<int>(std::floor(s.x));
    const int cy = static_cast<int>(std::floor(s.y));

    f32 grass = 0.f, forest = 0.f, mountain = 0.f, wetland = 0.f;
    f32 rivers = 0.f, fertile = 0.f, stone = 0.f, iron = 0.f;
    f32 water = 0.f, luxuryRes = 0.f, roads = 0.f, markets = 0.f;

    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        const Tile* t = w.tileAt(cx + dx, cy + dy);
        if (t == nullptr) {
          continue;
        }
        // The town centre works its own tile fully; neighbours contribute
        // less, diagonals less again.
        const f32 k = (dx == 0 && dy == 0) ? 1.f
                      : ((dx == 0 || dy == 0) ? 0.5f : 0.35f);

        grass += k * t->weights[static_cast<std::size_t>(Biome::Grass)];
        forest += k * t->weights[static_cast<std::size_t>(Biome::Forest)];
        mountain += k * t->weights[static_cast<std::size_t>(Biome::Mountain)];
        wetland += k * t->weights[static_cast<std::size_t>(Biome::Wetland)];

        if ((t->river & 1u) != 0u) {
          rivers += k;
        }
        if ((t->resources & sim_detail::RES_FERTILE) != 0u) {
          fertile += k;
        }
        if ((t->resources & sim_detail::RES_STONE) != 0u) {
          stone += k;
        }
        if ((t->resources & sim_detail::RES_IRON) != 0u) {
          iron += k;
        }
        if ((t->resources & sim_detail::RES_WATER) != 0u) {
          water += k;
        }
        if ((t->resources & sim_detail::RES_LUXURY) != 0u) {
          luxuryRes += k;
        }
        if ((t->infrastructure & sim_detail::INFRA_ROAD) != 0u) {
          roads += k;
        }
        if ((t->infrastructure & sim_detail::INFRA_MARKET) != 0u) {
          markets += k;
        }
      }
    }

    out[static_cast<std::size_t>(Resource::Food)] =
        grass * 3.2f + wetland * 1.8f + rivers * 0.9f + fertile * 0.6f +
        water * 0.25f + roads * 0.15f;
    out[static_cast<std::size_t>(Resource::Wood)] =
        forest * 1.6f + roads * 0.05f;
    out[static_cast<std::size_t>(Resource::Stone)] =
        mountain * 1.1f + stone * 0.45f;
    out[static_cast<std::size_t>(Resource::Iron)] =
        mountain * 0.45f + iron * 0.4f;
    // Luxuries are a trade/wealth activity rather than a raw terrain yield.
    out[static_cast<std::size_t>(Resource::Luxury)] =
        std::max(0.f, s.wealth) * 0.006f + luxuryRes * 0.8f + markets * 0.3f;

    for (f32& value : out) {
      if (!std::isfinite(value) || value < 0.f) {
        value = 0.f;
      }
    }
    return out;
  }

  // Daily tax take: a fraction of both accumulated wealth and population.
  static f32 taxRevenue(const Settlement& s, f32 taxRate) {
    const f32 rate = std::clamp(taxRate, 0.f, 1.f);
    return rate * (0.02f * std::max(0.f, s.pop) +
                   0.05f * std::max(0.f, s.wealth));
  }

  // Collect one day of tax. Rates above 0.25 are resented and visibly erode
  // both disposable wealth and contentment.
  static void applyTax(Settlement& s, f32 taxRate) {
    const f32 rate = std::clamp(taxRate, 0.f, 1.f);
    s.wealth = std::max(0.f, s.wealth - taxRevenue(s, rate));
    if (rate > 0.25f) {
      const f32 burden = rate - 0.25f;
      s.satisfaction = std::clamp(s.satisfaction - burden * 0.12f, 0.f, 1.f);
    }
  }
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_ECONOMY_HPP
