#ifndef TERRAFORGE_POL_SATISFACTION_HPP
#define TERRAFORGE_POL_SATISFACTION_HPP

#include <algorithm>
#include <cmath>
#include <vector>

#include "terraforge/pol/Faction.hpp"
#include "terraforge/pol/Kingdom.hpp"

namespace tf {
namespace pol_detail {

inline KingdomMetrics defaultMetrics() { return KingdomMetrics{}; }

// Works with any map-like container of (id, Family) pairs. Iteration order of
// std::map makes the resulting aggregates deterministic.
template <class FamilyContainer>
std::vector<const Family*> collectFamilies(u64 kingdomId,
                                           const FamilyContainer& families) {
  std::vector<const Family*> result;
  for (const auto& entry : families) {
    const Family& family = entry.second;
    if (family.kingdom == kingdomId) {
      result.push_back(&family);
    }
  }
  return result;
}

inline f32 meanTraditionalism(const std::vector<const Family*>& families) {
  if (families.empty()) {
    return 0.f;
  }
  f32 sum = 0.f;
  for (const Family* family : families) {
    sum += clampAxis(family->ideology.traditionalist);
  }
  return clampAxis(sum / static_cast<f32>(families.size()));
}

// Multi-factor, class-specific satisfaction. Offices alter the inputs rather
// than being added as opaque bonuses: generals reduce war weariness,
// chancellors reduce the felt tax burden and governors improve food security.
inline f32 satisfactionFor(const Kingdom& kingdom,
                           const std::vector<const Family*>& families,
                           const OfficeSummary& offices,
                           const KingdomMetrics& metrics, int socialClass,
                           bool core) {
  const f32 food = clamp01(metrics.foodSecurity + 0.03f * offices.governors -
                           (core ? 0.f : 0.06f));
  const f32 tax = clamp01(metrics.taxBurden - 0.02f * offices.chancellors +
                          (core ? 0.f : 0.02f));
  const f32 war = clamp01(metrics.warExhaustion -
                          0.03f * offices.generals +
                          (core ? 0.f : 0.02f));
  const f32 cohesion = clamp01(metrics.culturalCohesion -
                               (core ? 0.f : 0.08f));
  const f32 corruption = clamp01(metrics.corruption);
  const f32 legitimacy = clamp01(kingdom.legitimacy);
  const f32 treasury = clamp01(kingdom.treasury / 150.f);
  const f32 traditionalism = meanTraditionalism(families);

  f32 value = 0.f;
  switch (socialClass) {
    case 0:  // peasants: food and taxes dominate
      value = 0.10f + 0.50f * food + 0.22f * (1.f - tax) + 0.10f * legitimacy -
              0.18f * war - 0.08f * corruption;
      break;
    case 1: {  // merchants: corruption and trade restrictions dominate
      const f32 restriction = clamp01(1.60f * clamp01(kingdom.taxRate) +
                                      0.50f * corruption +
                                      0.15f * clamp01(kingdom.militaryBudget));
      value = 0.18f + 0.25f * food + 0.20f * treasury +
              0.25f * (1.f - corruption) + 0.20f * (1.f - restriction) +
              0.10f * legitimacy - 0.12f * war;
      break;
    }
    case 2: {  // nobility: loss of office share means loss of power
      const f32 officeShare = offices.families > 0
                                  ? static_cast<f32>(offices.holders) /
                                        static_cast<f32>(offices.families)
                                  : 0.f;
      const f32 power = clamp01(2.f * officeShare + 0.30f * legitimacy +
                                0.20f * clamp01(kingdom.prestige / 100.f));
      value = 0.12f + 0.45f * power + 0.18f * traditionalism +
              0.15f * legitimacy - 0.15f * war - 0.15f * corruption;
      if (kingdom.government == Government::Monarchy ||
          kingdom.government == Government::Theocracy) {
        value += 0.06f;
      }
      break;
    }
    case 3:  // clergy: cohesion and recognised religion dominate
      value = 0.12f + 0.45f * cohesion + 0.18f * legitimacy +
              0.15f * traditionalism + 0.12f * treasury -
              0.10f * corruption - 0.12f * war;
      if (kingdom.government == Government::Theocracy) {
        value += 0.12f;
      } else if (kingdom.government == Government::Republic) {
        value -= 0.05f;
      }
      break;
    default:
      return 0.f;
  }

  if (!core) {
    // Frontier regions are less protected and less integrated, but merchants
    // find more opportunity there.
    if (socialClass == 1) {
      value += 0.02f;
    } else if (socialClass == 2) {
      value -= 0.05f;
    } else if (socialClass == 3) {
      value -= 0.06f;
    } else {
      value -= 0.03f;
    }
  }
  return clamp01(value);
}

inline f32 averageSatisfaction(const Kingdom& kingdom,
                               const std::vector<const Family*>& families,
                               const OfficeSummary& offices,
                               const KingdomMetrics& metrics) {
  f32 coreSum = 0.f;
  f32 frontierSum = 0.f;
  for (int socialClass = 0; socialClass < 4; ++socialClass) {
    coreSum += satisfactionFor(kingdom, families, offices, metrics, socialClass, true);
    frontierSum +=
        satisfactionFor(kingdom, families, offices, metrics, socialClass, false);
  }
  const f32 core = coreSum / 4.f;
  const f32 frontier = frontierSum / 4.f;
  return clamp01(0.7f * core + 0.3f * frontier);
}

}  // namespace pol_detail
}  // namespace tf

#endif  // TERRAFORGE_POL_SATISFACTION_HPP
