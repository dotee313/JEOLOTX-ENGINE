#ifndef TERRAFORGE_SIM_WARSIM_HPP
#define TERRAFORGE_SIM_WARSIM_HPP

// Milestone 5: deterministic army movement and combat. No global randomness:
// every combat jitter is a splitmix64 function of the simulation seed and the
// participating army ids.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/sim/Army.hpp"

namespace tf {
namespace war_detail {

inline u64 splitmix64(u64 value) noexcept {
  value += 0x9E3779B97F4A7C15ull;
  value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
  value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
  return value ^ (value >> 31);
}

// Uniform value in [0, 1) derived solely from the seed, the combatants and a
// small salt. Stateless so two simulations with the same seed always agree.
inline f32 combatRoll(unsigned seed, u64 salt, u64 a, u64 b) noexcept {
  u64 mixed = static_cast<u64>(seed);
  mixed ^= a * 0x9E3779B97F4A7C15ull;
  mixed ^= b * 0xBF58476D1CE4E5B9ull;
  mixed ^= salt * 0x94D049BB133111EBull;
  return static_cast<f32>(splitmix64(mixed) >> 40) * (1.f / 16777216.f);
}

}  // namespace war_detail

class WarSim {
 public:
  explicit WarSim(unsigned seed = 1337u) : seed_(seed) {}

  Army& spawn(int owner, UnitKind kind, f32 x, f32 y) {
    Army army;
    army.id = nextId_++;
    army.owner = owner;
    army.kind = kind;
    army.x = std::isfinite(x) ? std::max(0.f, x) : 0.f;
    army.y = std::isfinite(y) ? std::max(0.f, y) : 0.f;
    armies_.push_back(army);
    return armies_.back();
  }

  const Army* get(u64 id) const {
    const int index = indexOf(id);
    return index < 0 ? nullptr : &armies_[static_cast<std::size_t>(index)];
  }

  std::vector<Army>& armies() { return armies_; }
  const std::vector<Army>& armies() const { return armies_; }

  bool moveTo(u64 id, Vec2i goal, const World& w) {
    const int index = indexOf(id);
    if (index < 0 || !armies_[static_cast<std::size_t>(index)].alive) {
      return false;
    }
    Army& army = armies_[static_cast<std::size_t>(index)];
    if (goal.x < 0 || goal.y < 0) {
      army.goal = Vec2i{-1, -1};  // clear goal
      return true;
    }
    if (w.width() <= 0 || w.height() <= 0) {
      return false;
    }
    army.goal = Vec2i{std::clamp(goal.x, 0, w.width() - 1),
                      std::clamp(goal.y, 0, w.height() - 1)};
    return true;
  }

  void tick(f32 dt, const World& w, ControlField& control) {
    if (!std::isfinite(dt) || dt <= 0.f || w.width() <= 0 || w.height() <= 0) {
      return;
    }

    for (std::size_t i = 0; i < armies_.size(); ++i) {
      Army& army = armies_[i];
      if (!army.alive) {
        continue;
      }

      // Supply follows nearby friendly control; isolation starves the army.
      const f32 support = supportAt(army, w, control);
      army.supply = std::clamp(
          army.supply + dt * (support > army.supply
                                  ? 0.08f * (support - army.supply)
                                  : -0.06f * (army.supply - support)),
          0.f, 1.f);
      army.morale = std::clamp(
          army.morale +
              dt * (army.supply < 0.4f ? -0.05f * (0.4f - army.supply)
                                       : 0.01f * (0.7f - army.morale)),
          0.f, 1.f);

      advance(army, w, dt);
      control.projectArmy(army.owner, army.x, army.y,
                          0.12f + 0.28f * army.supply);
    }

    // Resolve each hostile pair at most once per step.
    for (std::size_t i = 0; i < armies_.size(); ++i) {
      if (!armies_[i].alive) {
        continue;
      }
      for (std::size_t j = i + 1; j < armies_.size(); ++j) {
        if (!armies_[j].alive || armies_[i].owner == armies_[j].owner) {
          continue;
        }
        const f32 dx = armies_[i].x - armies_[j].x;
        const f32 dy = armies_[i].y - armies_[j].y;
        if (std::sqrt(dx * dx + dy * dy) > 1.25f) {
          continue;
        }
        const int winner = fight(armies_[i].id, armies_[j].id, w);
        if (winner >= 0 && armies_[static_cast<std::size_t>(winner)].alive) {
          Army& victor = armies_[static_cast<std::size_t>(winner)];
          control.projectArmy(victor.owner, victor.x, victor.y,
                              0.3f + 0.3f * victor.supply);
        }
      }
    }
  }

  // Effective movement/combat factor of a unit on a tile. Land units suffer
  // on water; mountains favour infantry, open ground favours cavalry, forests
  // favour archers, and ships rule the sea.
  f32 terrainModifier(const World& w, Vec2i tile, UnitKind kind) const {
    const Tile* t = w.tileAt(tile.x, tile.y);
    if (t == nullptr) {
      return 1.f;
    }
    int biome = -1;
    f32 bestWeight = 0.f;
    for (int b = 0; b < static_cast<int>(Biome::COUNT); ++b) {
      const f32 weight = t->weights[static_cast<std::size_t>(b)];
      if (weight > bestWeight) {
        bestWeight = weight;
        biome = b;
      }
    }
    if (bestWeight <= 0.f) {
      biome = static_cast<int>(t->terrain);
    }
    if (biome < 0 || biome >= static_cast<int>(Biome::COUNT)) {
      return 1.f;
    }

    const bool ship = kind == UnitKind::Ship;
    f32 base = 1.f;
    switch (static_cast<Biome>(biome)) {
      case Biome::Ocean:
        base = ship ? 1.20f : 0.30f;
        break;
      case Biome::Beach:
        base = ship ? 1.00f : 0.72f;
        break;
      case Biome::Grass:
        base = 1.00f;
        break;
      case Biome::Forest:
        base = 0.80f;
        break;
      case Biome::Desert:
        base = 0.90f;
        break;
      case Biome::Mountain:
        base = 0.72f;
        break;
      case Biome::Snow:
        base = 0.78f;
        break;
      case Biome::Wetland:
        base = 0.68f;
        break;
      case Biome::COUNT:
        break;
    }

    f32 factor = 1.f;
    if (ship) {
      factor = biome == static_cast<int>(Biome::Ocean) ||
                       biome == static_cast<int>(Biome::Beach) ||
                       biome == static_cast<int>(Biome::Wetland)
                   ? 1.f
                   : 0.25f;
    } else if (kind == UnitKind::Infantry) {
      factor = biome == static_cast<int>(Biome::Mountain) ? 1.45f
               : biome == static_cast<int>(Biome::Forest) ? 1.05f
               : biome == static_cast<int>(Biome::Snow)   ? 1.15f
                                                           : 1.f;
    } else if (kind == UnitKind::Archer) {
      factor = biome == static_cast<int>(Biome::Forest)   ? 1.40f
               : biome == static_cast<int>(Biome::Mountain) ? 1.20f
                                                             : 1.f;
    } else {  // Cavalry
      factor = biome == static_cast<int>(Biome::Grass)     ? 1.30f
               : biome == static_cast<int>(Biome::Desert)  ? 1.15f
               : biome == static_cast<int>(Biome::Forest)  ? 0.60f
               : biome == static_cast<int>(Biome::Mountain) ? 0.50f
                                                             : 0.85f;
    }

    f32 modifier = base * factor;
    if ((t->infrastructure & 1u) != 0u) {  // road
      modifier *= 1.12f;
    }
    return std::clamp(modifier, 0.05f, 2.f);
  }

  void resolveCombat(u64 a, u64 b, const World& w) {
    fight(a, b, w);
  }

  unsigned seed() const { return seed_; }

  void setSeed(unsigned seed) { seed_ = seed; }

 private:
  int indexOf(u64 id) const {
    for (std::size_t i = 0; i < armies_.size(); ++i) {
      if (armies_[i].id == id) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }

  Vec2i tileOf(const Army& army, const World& w) const {
    return Vec2i{std::clamp(static_cast<int>(std::floor(army.x)), 0,
                            w.width() - 1),
                 std::clamp(static_cast<int>(std::floor(army.y)), 0,
                            w.height() - 1)};
  }

  f32 supportAt(const Army& army, const World& w,
                const ControlField& control) const {
    const Vec2i here = tileOf(army, w);
    f32 support = 0.f;
    for (int dy = -2; dy <= 2; ++dy) {
      for (int dx = -2; dx <= 2; ++dx) {
        const int x = here.x + dx;
        const int y = here.y + dy;
        if (x < 0 || y < 0 || x >= w.width() || y >= w.height()) {
          continue;
        }
        const int index = x + y * w.width();
        const f32 value = control.get(army.owner, index);
        const f32 weight =
            std::exp(-0.5f * std::sqrt(static_cast<f32>(dx * dx + dy * dy)));
        support = std::max(support, value * weight);
      }
    }
    return std::clamp(support, 0.f, 1.f);
  }

  // Greedy descent toward the goal: pick the neighbouring tile with the best
  // distance-to-goal / terrain-cost ratio, then walk toward its centre.
  void advance(Army& army, const World& w, f32 dt) const {
    if (army.goal.x < 0 || army.goal.y < 0) {
      return;
    }
    const Vec2i here = tileOf(army, w);
    const f64 goalX = static_cast<f64>(army.goal.x) + 0.5;
    const f64 goalY = static_cast<f64>(army.goal.y) + 0.5;
    const auto score = [&](int x, int y) -> f64 {
      const f64 dx = goalX - (static_cast<f64>(x) + 0.5);
      const f64 dy = goalY - (static_cast<f64>(y) + 0.5);
      const f64 distance = std::sqrt(dx * dx + dy * dy);
      const f64 modifier = std::max(
          0.05, static_cast<f64>(terrainModifier(w, Vec2i{x, y}, army.kind)));
      return distance / modifier;
    };

    Vec2i target = here;
    f64 best = score(here.x, here.y);
    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        if (dx == 0 && dy == 0) {
          continue;
        }
        const int x = here.x + dx;
        const int y = here.y + dy;
        if (x < 0 || y < 0 || x >= w.width() || y >= w.height()) {
          continue;
        }
        const f64 candidate = score(x, y);
        if (candidate + 1e-9 < best) {
          best = candidate;
          target = Vec2i{x, y};
        }
      }
    }

    f64 tx = goalX;
    f64 ty = goalY;
    if (target.x != here.x || target.y != here.y) {
      tx = static_cast<f64>(target.x) + 0.5;
      ty = static_cast<f64>(target.y) + 0.5;
    }
    const f64 dx = tx - static_cast<f64>(army.x);
    const f64 dy = ty - static_cast<f64>(army.y);
    const f64 distance = std::sqrt(dx * dx + dy * dy);
    if (distance < 1e-6) {
      return;
    }
    const f32 modifier = terrainModifier(w, here, army.kind);
    const f64 step = std::min(
        distance,
        static_cast<f64>(army.speed) * static_cast<f64>(modifier) *
            (0.55 + 0.45 * static_cast<f64>(army.morale)) *
            (0.40 + 0.60 * static_cast<f64>(army.supply)) *
            static_cast<f64>(dt));
    army.x = std::clamp(static_cast<f32>(static_cast<f64>(army.x) +
                                         dx / distance * step),
                        0.f, static_cast<f32>(w.width() - 1));
    army.y = std::clamp(static_cast<f32>(static_cast<f64>(army.y) +
                                         dy / distance * step),
                        0.f, static_cast<f32>(w.height() - 1));
  }

  f32 power(const Army& army, const World& w, Vec2i tile, u64 a, u64 b,
            u64 salt) const {
    const f32 attack = std::max(0.f, army.attack);
    const f32 morale = std::clamp(army.morale, 0.f, 1.f);
    const f32 supply = std::clamp(army.supply, 0.f, 1.f);
    const f32 modifier = terrainModifier(w, tile, army.kind);
    const f32 jitter = 0.97f + 0.06f * war_detail::combatRoll(seed_, salt, a, b);
    return std::max(0.01f, attack * (0.45f + 0.55f * morale) *
                                   (0.35f + 0.65f * supply) * modifier *
                                   jitter);
  }

  // Returns the surviving winner index, or -1 when no exchange took place.
  int fight(u64 a, u64 b, const World& w) {
    const int ia = indexOf(a);
    const int ib = indexOf(b);
    if (ia < 0 || ib < 0 || ia == ib) {
      return -1;
    }
    if (!armies_[static_cast<std::size_t>(ia)].alive ||
        !armies_[static_cast<std::size_t>(ib)].alive) {
      return -1;
    }
    const Vec2i tileA = tileOf(armies_[static_cast<std::size_t>(ia)], w);
    const Vec2i tileB = tileOf(armies_[static_cast<std::size_t>(ib)], w);
    const f32 powerA = power(armies_[static_cast<std::size_t>(ia)], w, tileA, a,
                             b, 0);
    const f32 powerB = power(armies_[static_cast<std::size_t>(ib)], w, tileB, a,
                             b, 1);
    const int winner = powerA >= powerB ? ia : ib;
    const int loser = powerA >= powerB ? ib : ia;
    const f32 ratio = std::min(
        1.f, std::abs(powerA - powerB) / std::max(0.05f,
                                                  std::max(powerA, powerB)));
    const f32 damage = 12.f + 14.f * ratio;

    Army& defeated = armies_[static_cast<std::size_t>(loser)];
    defeated.hp = std::max(0.f, defeated.hp - damage);
    defeated.morale = std::max(0.f, defeated.morale - 0.12f);
    if (defeated.hp <= 1e-5f) {
      defeated.hp = 0.f;
      defeated.alive = false;
    }

    Army& victor = armies_[static_cast<std::size_t>(winner)];
    const f32 selfLoss =
        1.f + 3.f * (1.f - std::clamp(victor.supply, 0.f, 1.f)) +
        2.f * (1.f - std::clamp(victor.morale, 0.f, 1.f));
    victor.hp = std::max(0.f, victor.hp - selfLoss);
    if (victor.hp <= 1e-5f) {
      victor.hp = 0.f;
      victor.alive = false;
      return -1;
    }
    return winner;
  }

  unsigned seed_;
  u64 nextId_ = 1;
  std::vector<Army> armies_;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_WARSIM_HPP
