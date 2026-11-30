#ifndef TERRAFORGE_SIM_ARMY_HPP
#define TERRAFORGE_SIM_ARMY_HPP

// Milestone 5: movable military units. Plain aggregate data; WarSim owns the
// registry and drives the simulation.

#include "terraforge/core/Types.hpp"

namespace tf {

enum class UnitKind : u8 { Infantry = 0, Archer = 1, Cavalry = 2, Ship = 3 };

struct Army {
  u64 id = 0;
  int owner = -1;
  UnitKind kind = UnitKind::Infantry;
  f32 x = 0, y = 0;
  f32 hp = 35.f;
  f32 morale = 0.7f;
  f32 supply = 1.f;
  f32 attack = 3.5f;
  f32 speed = 1.4f;
  Vec2i goal{-1, -1};
  bool alive = true;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_ARMY_HPP
