#ifndef TERRAFORGE_SIM_SETTLEMENT_HPP
#define TERRAFORGE_SIM_SETTLEMENT_HPP

#include <array>

#include "terraforge/core/Types.hpp"

namespace tf {

enum class Resource : u8 {
  Food = 0,
  Wood = 1,
  Stone = 2,
  Iron = 3,
  Luxury = 4,
  COUNT
};

inline constexpr int RESOURCE_COUNT = static_cast<int>(Resource::COUNT);

struct Settlement {
  u64 id = 0;
  f32 x = 0, y = 0;
  int owner = -1;
  f32 pop = 0, food = 0, housing = 0, sanitation = 0.5f, defense = 0.f;
  f32 wealth = 0.f;
  std::array<f32, RESOURCE_COUNT> stock{};
  f32 satisfaction = 0.5f;
  bool alive = true;
};

struct TradeRoute {
  u64 id = 0, a = 0, b = 0;
  f32 wealth = 0.f, distance = 0.f;
  bool blocked = false;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_SETTLEMENT_HPP
