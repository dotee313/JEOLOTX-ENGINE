#ifndef TERRAFORGE_POL_KINGDOM_HPP
#define TERRAFORGE_POL_KINGDOM_HPP

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/pol/Ideology.hpp"

namespace tf {

enum class Government : u8 { Monarchy = 0, Republic = 1, Junta = 2, Theocracy = 3 };

// Aggregated inputs supplied by the caller; politics never reaches into
// Settlement or Economy directly.
struct KingdomMetrics {
  f32 foodSecurity = 0.7f, taxBurden = 0.1f, warExhaustion = 0.f;
  f32 culturalCohesion = 0.6f, corruption = 0.1f;
  f32 victories = 0.f, defeats = 0.f, heirStrength = 0.6f;
};

struct Kingdom {
  u64 id = 0;
  std::string name;
  Government government = Government::Monarchy;
  f32 legitimacy = 0.7f, treasury = 100.f, prestige = 50.f;
  u64 rulerFamily = 0;
  std::vector<u64> families;
  f32 taxRate = 0.1f, militaryBudget = 0.2f;
  bool alive = true, inRebellion = false, vassal = false;
  u64 overlord = 0;
  f32 vassalLoyalty = 0.7f;
};

namespace pol_detail {

// Succession crisis: a bankrupt ruling house with no credible heir.
inline bool successionCrisis(f32 rulerPrestige, f32 heirStrength) {
  return rulerPrestige < 20.f && heirStrength < 0.3f;
}

// Juntas survive on victories; accumulating defeats produces a coup risk.
inline f32 coupRisk(const KingdomMetrics& metrics, f32 legitimacy) {
  const f32 defeats = std::max(0.f, metrics.defeats);
  const f32 victories = std::max(0.f, metrics.victories);
  return clamp01(0.22f * defeats + 0.25f * clamp01(metrics.warExhaustion) +
                 0.10f * (1.f - clamp01(legitimacy)) - 0.12f * victories);
}

// Theocracies fracture when cohesion collapses: heresy risk rises fast.
inline f32 heresyRisk(const KingdomMetrics& metrics, f32 clergySatisfaction,
                      f32 legitimacy) {
  const f32 cohesion = clamp01(metrics.culturalCohesion);
  const f32 heresy = std::max(0.f, 0.45f - cohesion) * 1.8f;
  return clamp01(heresy + 0.30f * (1.f - clamp01(clergySatisfaction)) +
                 0.08f * (1.f - clamp01(legitimacy)));
}

// Per-government legitimacy target. Each government listens to different
// signals; all of them are clamped to [0, 1].
inline f32 legitimacyTarget(const Kingdom& kingdom, const KingdomMetrics& metrics,
                            f32 averageSatisfaction, f32 rulerPrestige) {
  f32 target = 0.f;
  switch (kingdom.government) {
    case Government::Monarchy:
      target = 0.14f + 0.34f * clamp01(metrics.heirStrength) +
               0.30f * clamp01(kingdom.prestige / 100.f) +
               0.18f * averageSatisfaction +
               0.08f * (1.f - clamp01(metrics.corruption)) -
               0.10f * clamp01(metrics.warExhaustion);
      break;
    case Government::Republic: {
      const f32 performance =
          clamp01(0.45f * clamp01(kingdom.treasury / 120.f) +
                  0.55f * clamp01(metrics.foodSecurity) -
                  0.40f * clamp01(metrics.taxBurden));
      target = 0.10f + 0.32f * performance + 0.58f * averageSatisfaction -
               0.06f * clamp01(metrics.corruption);
      break;
    }
    case Government::Junta: {
      const f32 victories = std::max(0.f, metrics.victories);
      const f32 defeats = std::max(0.f, metrics.defeats);
      const f32 winShare = victories / (victories + defeats + 1.f);
      target = 0.10f + 0.55f * winShare + 0.20f * averageSatisfaction +
               0.10f * (1.f - clamp01(metrics.warExhaustion)) -
               0.18f * clamp01(defeats / 4.f);
      break;
    }
    case Government::Theocracy:
      target = 0.10f + 0.48f * clamp01(metrics.culturalCohesion) +
               0.34f * averageSatisfaction +
               0.12f * clamp01(kingdom.prestige / 100.f) -
               0.12f * clamp01(0.45f - metrics.culturalCohesion) -
               0.08f * clamp01(metrics.corruption);
      break;
  }
  if (successionCrisis(rulerPrestige, metrics.heirStrength)) {
    target = std::min(target, 0.08f);
  }
  return clamp01(target);
}

// Republics need a functioning economy as well as content subjects.
inline f32 economicPerformance(const Kingdom& kingdom,
                               const KingdomMetrics& metrics) {
  return clamp01(0.45f * clamp01(kingdom.treasury / 120.f) +
                 0.55f * clamp01(metrics.foodSecurity) -
                 0.40f * clamp01(metrics.taxBurden));
}

}  // namespace pol_detail

}  // namespace tf

#endif  // TERRAFORGE_POL_KINGDOM_HPP
