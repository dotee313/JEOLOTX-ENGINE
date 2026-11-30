#ifndef TERRAFORGE_SIM_SETTLEMENTSIM_HPP
#define TERRAFORGE_SIM_SETTLEMENTSIM_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "terraforge/core/World.hpp"
#include "terraforge/sim/Economy.hpp"
#include "terraforge/sim/Rng.hpp"
#include "terraforge/sim/Settlement.hpp"

namespace tf {
namespace sim_detail {

inline constexpr f32 MIGRATION_RANGE = 32.f;  // tiles

}  // namespace sim_detail

class SettlementSim {
 public:
  explicit SettlementSim(unsigned seed = 1337u) : seed_(seed), rng_(seed) {}

  Settlement& spawn(const World& w, f32 x, f32 y, int owner, f32 pop = 100.f) {
    Settlement s;
    s.id = nextId_++;
    s.x = std::clamp(x, 0.f, static_cast<f32>(std::max(0, w.width() - 1)));
    s.y = std::clamp(y, 0.f, static_cast<f32>(std::max(0, w.height() - 1)));
    s.owner = owner;
    s.pop = std::max(0.f, pop);
    s.housing = s.pop * 1.2f;
    s.food = s.pop * 0.8f;
    s.sanitation = 0.5f;
    s.defense = 0.f;
    s.wealth = 0.f;
    s.satisfaction = 0.5f;
    s.alive = true;

    // One day of local yield seeds the storehouses; a small seeded jitter
    // keeps different worlds from being perfectly identical.
    const auto local = Economy::production(w, s);
    for (int i = 0; i < RESOURCE_COUNT; ++i) {
      s.stock[static_cast<std::size_t>(i)] =
          local[static_cast<std::size_t>(i)] *
          (0.95f + 0.1f * rng_.unit());
    }

    settlements_.push_back(s);
    return settlements_.back();
  }

  bool remove(u64 id) {
    const auto it = std::find_if(
        settlements_.begin(), settlements_.end(),
        [id](const Settlement& s) { return s.id == id; });
    if (it == settlements_.end()) {
      return false;
    }
    settlements_.erase(it);
    // Routes with a missing endpoint cannot carry anything.
    routes_.erase(std::remove_if(routes_.begin(), routes_.end(),
                                 [id](const TradeRoute& r) {
                                   return r.a == id || r.b == id;
                                 }),
                  routes_.end());
    return true;
  }

  const Settlement* get(u64 id) const {
    const auto it = std::find_if(
        settlements_.begin(), settlements_.end(),
        [id](const Settlement& s) { return s.id == id; });
    return it == settlements_.end() ? nullptr : &*it;
  }

  std::vector<Settlement>& settlements() { return settlements_; }
  const std::vector<Settlement>& settlements() const { return settlements_; }

  TradeRoute& link(u64 a, u64 b) {
    for (TradeRoute& r : routes_) {
      if ((r.a == a && r.b == b) || (r.a == b && r.b == a)) {
        return r;
      }
    }

    TradeRoute route;
    route.id = nextId_++;
    route.a = a;
    route.b = b;
    const Settlement* sa = get(a);
    const Settlement* sb = get(b);
    if (sa != nullptr && sb != nullptr) {
      const f32 dx = sb->x - sa->x;
      const f32 dy = sb->y - sa->y;
      route.distance = std::sqrt(dx * dx + dy * dy);
    } else {
      // A route to a missing settlement is inert rather than crashing.
      route.blocked = true;
    }
    routes_.push_back(route);
    return routes_.back();
  }

  std::vector<TradeRoute>& routes() { return routes_; }
  const std::vector<TradeRoute>& routes() const { return routes_; }

  void tick(World& w, f32 dt, f32 taxRate = 0.1f) {
    if (!std::isfinite(dt) || dt <= 0.f) {
      return;
    }
    dayAccum_ += dt;
    while (dayAccum_ >= 1.f - 1e-5f) {
      dayAccum_ -= 1.f;
      if (dayAccum_ < 0.f) {
        dayAccum_ = 0.f;
      }
      stepOneDay(w, taxRate);
    }
  }

  void setSeed(unsigned seed) {
    seed_ = seed;
    rng_ = Rng(seed);
    dayAccum_ = 0.f;
  }

 private:
  int indexOf(u64 id) const {
    for (std::size_t i = 0; i < settlements_.size(); ++i) {
      if (settlements_[i].id == id) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }

  void stepOneDay(World& w, f32 taxRate) {
    const std::size_t count = settlements_.size();
    std::vector<std::array<f32, RESOURCE_COUNT>> prod(count);
    for (std::size_t i = 0; i < count; ++i) {
      prod[i] = settlements_[i].alive ? Economy::production(w, settlements_[i])
                                      : std::array<f32, RESOURCE_COUNT>{};
    }

    // Production, consumption, taxation, contentment and demographics.
    for (std::size_t i = 0; i < count; ++i) {
      Settlement& s = settlements_[i];
      if (!s.alive) {
        continue;
      }

      for (int r = 0; r < RESOURCE_COUNT; ++r) {
        s.stock[static_cast<std::size_t>(r)] +=
            prod[i][static_cast<std::size_t>(r)];
      }

      const f32 need = std::max(0.f, s.pop * sim_detail::FOOD_PER_CAPITA);
      const f32 available =
          std::max(0.f, s.food) +
          std::max(0.f, s.stock[static_cast<std::size_t>(Resource::Food)]);
      const f32 eaten = std::min(need, available);
      const f32 fromFood = std::min(eaten, std::max(0.f, s.food));
      s.food = std::max(0.f, s.food - fromFood);
      s.stock[static_cast<std::size_t>(Resource::Food)] -= eaten - fromFood;
      const f32 foodSecurity = need > 1e-6f ? eaten / need : 1.f;

      Economy::applyTax(s, taxRate);

      const f32 taxTerm = 1.f - std::clamp(taxRate * 2.5f, 0.f, 1.f);
      const f32 sanitTerm = std::clamp(s.sanitation, 0.f, 1.f);
      const f32 wealthTerm =
          std::clamp(s.wealth / (0.5f * s.pop + 1.f), 0.f, 1.f);
      const f32 housingTerm =
          std::clamp(s.housing / std::max(1.f, s.pop), 0.f, 1.25f) / 1.25f;
      const f32 target =
          std::clamp(0.34f * foodSecurity + 0.18f * taxTerm +
                         0.26f * sanitTerm + 0.22f * wealthTerm +
                         0.10f * housingTerm,
                     0.f, 1.f);
      s.satisfaction = std::clamp(s.satisfaction + 0.25f * (target - s.satisfaction),
                                  0.f, 1.f);

      const f32 capacity =
          std::clamp(s.housing / std::max(1.f, s.pop) - 1.f, 0.f, 1.f);
      const f32 health =
          std::clamp((s.sanitation - 0.25f) / 0.75f, 0.f, 1.f);
      const f32 births =
          s.pop * 0.02f * (0.25f + 0.75f * foodSecurity) *
          (0.6f + 0.4f * capacity) * (0.5f + 0.5f * health) *
          (0.4f + 0.6f * s.satisfaction) *
          (0.98f + 0.04f * rng_.unit());

      f32 deaths = s.pop * 0.002f;                              // baseline
      deaths += s.pop * 0.025f * (1.f - foodSecurity);          // famine
      if (s.sanitation < 0.35f) {
        deaths += s.pop * (0.35f - s.sanitation) * 0.03f;        // disease
      }
      if (s.defense < 0.f) {
        deaths += s.pop * std::min(1.f, -s.defense) * 0.015f;    // war
      }

      s.pop = std::max(0.f, s.pop + births - deaths);
      if (s.pop <= 1e-4f) {
        s.pop = 0.f;
        s.alive = false;
      }

      // Prosperity slowly improves housing and sanitation.
      if (s.alive && s.wealth > 0.4f * s.pop) {
        s.housing += 0.01f * std::clamp(s.satisfaction, 0.f, 1.f);
        s.sanitation = std::clamp(
            s.sanitation + 0.001f * std::clamp(s.wealth / (s.pop + 1.f), 0.f, 1.f),
            0.f, 1.f);
      }
    }

    // Trade: both ends gain wealth from the combined local output, scaled
    // down by distance. Blocked routes are completely inert.
    for (TradeRoute& route : routes_) {
      if (route.blocked) {
        continue;
      }
      const int ia = indexOf(route.a);
      const int ib = indexOf(route.b);
      if (ia < 0 || ib < 0) {
        continue;
      }
      Settlement& a = settlements_[static_cast<std::size_t>(ia)];
      Settlement& b = settlements_[static_cast<std::size_t>(ib)];
      if (!a.alive || !b.alive) {
        continue;
      }

      f32 outputA = 0.f, outputB = 0.f;
      for (int r = 0; r < RESOURCE_COUNT; ++r) {
        outputA += prod[static_cast<std::size_t>(ia)][static_cast<std::size_t>(r)];
        outputB += prod[static_cast<std::size_t>(ib)][static_cast<std::size_t>(r)];
      }
      const f32 flow = 0.02f * (outputA + outputB) /
                       (1.f + 0.1f * std::max(0.f, route.distance));
      a.wealth += flow;
      b.wealth += flow;
      route.wealth += flow;
    }

    // Migration: discontent people move to the nearest reasonably close,
    // clearly happier settlement. Transfers are applied together so that
    // iteration order cannot influence the result.
    std::vector<f32> delta(count, 0.f);
    for (std::size_t i = 0; i < count; ++i) {
      const Settlement& from = settlements_[i];
      if (!from.alive || from.pop <= 1.f || from.satisfaction >= 0.45f) {
        continue;
      }

      int best = -1;
      f32 bestDistance = 0.f;
      for (std::size_t j = 0; j < count; ++j) {
        if (j == i) {
          continue;
        }
        const Settlement& to = settlements_[j];
        if (!to.alive || to.satisfaction <= 0.6f ||
            to.satisfaction - from.satisfaction <= 0.15f) {
          continue;
        }
        const f32 dx = to.x - from.x;
        const f32 dy = to.y - from.y;
        const f32 distance = std::sqrt(dx * dx + dy * dy);
        if (distance > sim_detail::MIGRATION_RANGE) {
          continue;
        }
        if (best < 0 || distance < bestDistance) {
          best = static_cast<int>(j);
          bestDistance = distance;
        }
      }

      if (best >= 0) {
        const Settlement& to = settlements_[static_cast<std::size_t>(best)];
        const f32 mood = std::clamp(to.satisfaction - from.satisfaction, 0.f, 1.f);
        const f32 moved = std::min(from.pop * 0.06f * mood, from.pop * 0.25f);
        delta[i] -= moved;
        delta[static_cast<std::size_t>(best)] += moved;
      }
    }

    for (std::size_t i = 0; i < count; ++i) {
      Settlement& s = settlements_[i];
      if (!s.alive) {
        continue;
      }
      s.pop = std::max(0.f, s.pop + delta[i]);
      if (s.pop <= 1e-4f) {
        s.pop = 0.f;
        s.alive = false;
      }
    }
  }

  unsigned seed_;
  u64 nextId_ = 1;
  std::vector<Settlement> settlements_;
  std::vector<TradeRoute> routes_;
  Rng rng_;
  f32 dayAccum_ = 0.f;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_SETTLEMENTSIM_HPP
