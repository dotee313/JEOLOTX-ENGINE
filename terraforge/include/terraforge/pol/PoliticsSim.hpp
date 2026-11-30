#ifndef TERRAFORGE_POL_POLITICSSIM_HPP
#define TERRAFORGE_POL_POLITICSSIM_HPP

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/pol/Diplomacy.hpp"
#include "terraforge/pol/Faction.hpp"
#include "terraforge/pol/Ideology.hpp"
#include "terraforge/pol/Kingdom.hpp"
#include "terraforge/pol/Satisfaction.hpp"

namespace tf {
namespace pol_detail {

// Local splitmix64: no global randomness, no clock, no rand().
class SplitMix64 {
 public:
  explicit SplitMix64(u64 seed) noexcept : state_(seed) {}

  u64 next() noexcept {
    u64 z = (state_ += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }

  f32 unit() noexcept {
    // High 24 bits map exactly onto float, keeping unit() within [0, 1).
    return static_cast<f32>(next() >> 40) * (1.f / 16777216.f);
  }

 private:
  u64 state_;
};

inline Ideology averageIdeology(const std::vector<const Family*>& families) {
  Ideology result;
  if (families.empty()) {
    return result;
  }
  f32 authoritarian = 0.f, militarist = 0.f, traditionalist = 0.f;
  for (const Family* family : families) {
    authoritarian += clampAxis(family->ideology.authoritarian);
    militarist += clampAxis(family->ideology.militarist);
    traditionalist += clampAxis(family->ideology.traditionalist);
  }
  const f32 count = static_cast<f32>(families.size());
  result.authoritarian = clampAxis(authoritarian / count);
  result.militarist = clampAxis(militarist / count);
  result.traditionalist = clampAxis(traditionalist / count);
  return result;
}

using GrievanceProfile = std::map<std::pair<std::string, int>, f32>;

inline GrievanceProfile grievanceProfile(const std::vector<const Family*>& families) {
  GrievanceProfile profile;
  for (const Family* family : families) {
    for (const Grievance& grievance : family->grievances) {
      const auto key = std::make_pair(grievance.text, grievance.targetKingdom);
      profile[key] += std::max(0.f, grievance.weight);
    }
  }
  return profile;
}

// Weighted Jaccard overlap; grievances with larger weights count for more.
inline f32 profileSimilarity(const GrievanceProfile& a, const GrievanceProfile& b) {
  GrievanceProfile uni = a;
  f32 intersection = 0.f;
  for (const auto& entry : b) {
    const auto it = uni.find(entry.first);
    if (it == uni.end()) {
      uni[entry.first] = entry.second;
    } else {
      intersection += std::min(it->second, entry.second);
      it->second = std::max(it->second, entry.second);
    }
  }
  f32 total = 0.f;
  for (const auto& entry : uni) {
    total += entry.second;
  }
  return total > 1e-6f ? clamp01(intersection / total) : 0.f;
}

}  // namespace pol_detail

// Header-only political simulation. All external inputs are aggregated
// metrics; there is no dependency on Settlement or Economy.
class FactionSystem {
 public:
  explicit FactionSystem(unsigned seed = 1337u)
      : seed_(seed), rng_(static_cast<u64>(seed)) {}

  Family& spawnFamily(u64 kingdom, const std::string& name, const Ideology& ide,
                      f32 wealth, f32 prestige) {
    Family family;
    family.id = nextFamilyId_++;
    family.name = name;
    family.wealth = std::max(0.f, wealth);
    family.prestige = pol_detail::clamp01(prestige / 100.f) * 100.f;
    family.ideology = ide;
    family.kingdom = kingdom;

    const auto inserted = families_.emplace(family.id, std::move(family));
    Family& stored = inserted.first->second;
    Kingdom* owner = mutableKingdom(kingdom);
    if (owner != nullptr) {
      owner->families.push_back(stored.id);
    }
    return stored;
  }

  Kingdom& spawnKingdom(const std::string& name, Government gov, u64 rulerFamily) {
    Kingdom kingdom;
    kingdom.id = nextKingdomId_++;
    kingdom.name = name;
    kingdom.government = gov;
    kingdom.rulerFamily = rulerFamily;
    kingdoms_.push_back(kingdom);
    return kingdoms_.back();
  }

  const Family* family(u64 id) const {
    const auto it = families_.find(id);
    return it == families_.end() ? nullptr : &it->second;
  }

  const Kingdom* kingdom(u64 id) const {
    for (const Kingdom& kingdom : kingdoms_) {
      if (kingdom.id == id) {
        return &kingdom;
      }
    }
    return nullptr;
  }

  std::vector<Kingdom>& kingdoms() { return kingdoms_; }
  const std::vector<Kingdom>& kingdoms() const { return kingdoms_; }

  void assignOffice(u64 kingdom, u64 familyId, const std::string& office) {
    Family* target = mutableFamily(familyId);
    Kingdom* owner = mutableKingdom(kingdom);
    if (target == nullptr || owner == nullptr || target->kingdom != kingdom) {
      return;
    }
    target->office = office;
    const std::string normalized = pol_detail::normalizeOffice(office);
    if (normalized.empty()) {
      return;
    }
    // An office has one holder per kingdom; replacing the holder prevents
    // "office share" from being diluted by stale appointments.
    for (const u64 otherId : owner->families) {
      Family* other = mutableFamily(otherId);
      if (other != nullptr && other->id != familyId &&
          pol_detail::normalizeOffice(other->office) == normalized) {
        other->office.clear();
      }
    }
  }

  // Records the aggregated metrics on every call; a whole year only elapses
  // when accumulated dt reaches 1.0.
  void tick(f32 dt, const std::unordered_map<u64, KingdomMetrics>& metrics) {
    if (!std::isfinite(dt) || dt <= 0.f) {
      return;
    }
    for (const Kingdom& kingdom : kingdoms_) {
      if (!kingdom.alive) {
        continue;
      }
      const auto it = metrics.find(kingdom.id);
      lastMetrics_[kingdom.id] =
          it == metrics.end() ? pol_detail::defaultMetrics() : it->second;
    }

    yearAccum_ += dt;
    while (yearAccum_ >= 1.f - 1e-6f) {
      yearAccum_ -= 1.f;
      if (yearAccum_ < 0.f) {
        yearAccum_ = 0.f;
      }
      stepYear(metrics);
    }
  }

  // Satisfaction 0..1 per class: 0 peasants, 1 merchants, 2 nobility,
  // 3 clergy; core=true for the heartland, false for the frontier.
  f32 satisfaction(u64 kingdom, int socialClass, bool core) const {
    const Kingdom* k = this->kingdom(kingdom);
    if (k == nullptr || socialClass < 0 || socialClass > 3) {
      return 0.f;
    }
    const auto families = pol_detail::collectFamilies(kingdom, families_);
    const auto offices = pol_detail::summarizeOffices(kingdom, families_);
    const KingdomMetrics metrics = metricsFor(kingdom);
    return pol_detail::satisfactionFor(*k, families, offices, metrics,
                                       socialClass, core);
  }

  // Internal conditions only: no war or external attack is required. When the
  // aligned conditions hold, the kingdom falls into rebellion and collapses.
  bool evaluateRevolution(u64 kingdomId, const KingdomMetrics& metrics) {
    Kingdom* k = mutableKingdom(kingdomId);
    if (k == nullptr || !k->alive) {
      return false;
    }

    const auto families = pol_detail::collectFamilies(kingdomId, families_);
    const auto offices = pol_detail::summarizeOffices(kingdomId, families_);
    const f32 average = pol_detail::averageSatisfaction(*k, families, offices, metrics);
    const f32 clergy = pol_detail::satisfactionFor(*k, families, offices, metrics, 3, true);
    const Family* ruler = family(k->rulerFamily);
    const f32 rulerPrestige = ruler != nullptr ? ruler->prestige : k->prestige;
    const f32 legitimacy = pol_detail::clamp01(k->legitimacy);
    const f32 food = pol_detail::clamp01(metrics.foodSecurity);
    const f32 tax = pol_detail::clamp01(metrics.taxBurden);

    bool revolution = false;
    switch (k->government) {
      case Government::Monarchy:
        revolution =
            (food < 0.35f && tax > 0.30f && legitimacy < 0.40f &&
             pol_detail::clamp01(metrics.heirStrength) < 0.35f) ||
            pol_detail::successionCrisis(rulerPrestige, metrics.heirStrength);
        break;
      case Government::Republic:
        revolution = pol_detail::economicPerformance(*k, metrics) < 0.28f &&
                     average < 0.35f && legitimacy < 0.45f;
        break;
      case Government::Junta:
        revolution = pol_detail::coupRisk(metrics, legitimacy) > 0.65f &&
                     legitimacy < 0.50f;
        break;
      case Government::Theocracy:
        revolution = pol_detail::heresyRisk(metrics, clergy, legitimacy) > 0.65f &&
                     legitimacy < 0.55f;
        break;
    }
    // A universally starving, disenfranchised population can topple any form
    // of government.
    if (average < 0.18f && legitimacy < 0.30f) {
      revolution = true;
    }

    if (!revolution) {
      return false;
    }
    k->inRebellion = true;
    k->alive = false;
    k->legitimacy = 0.f;
    return true;
  }

  // "Neighbours" are the other living kingdoms: the political layer has no
  // geography, so contagion is driven by ideology, grievances and conditions.
  std::vector<u64> spreadRevolution(u64 origin,
                                    f32 similarityThreshold = 0.6f) const {
    const Kingdom* originKingdom = kingdom(origin);
    if (originKingdom == nullptr) {
      return {};
    }
    const auto originFamilies = pol_detail::collectFamilies(origin, families_);
    const Ideology originIdeology = pol_detail::averageIdeology(originFamilies);
    const auto originGrievances = pol_detail::grievanceProfile(originFamilies);
    const KingdomMetrics originMetrics = metricsFor(origin);

    std::vector<u64> result;
    for (const Kingdom& candidate : kingdoms_) {
      if (candidate.id == origin || !candidate.alive) {
        continue;
      }
      const auto families = pol_detail::collectFamilies(candidate.id, families_);
      const Ideology ideology = pol_detail::averageIdeology(families);
      const auto grievances = pol_detail::grievanceProfile(families);
      const KingdomMetrics metrics = metricsFor(candidate.id);

      const f32 ideo = pol_detail::ideologySimilarity(originIdeology, ideology);
      const f32 grievance = pol_detail::profileSimilarity(originGrievances, grievances);
      const f32 diff = std::abs(originMetrics.foodSecurity - metrics.foodSecurity) +
                       std::abs(originMetrics.taxBurden - metrics.taxBurden) +
                       std::abs(originKingdom->legitimacy - candidate.legitimacy) +
                       std::abs(originMetrics.culturalCohesion -
                                metrics.culturalCohesion);
      const f32 conditions = pol_detail::clamp01(1.f - diff / 4.f);
      const f32 score = 0.45f * ideo + 0.40f * grievance + 0.15f * conditions;
      if (score >= similarityThreshold) {
        result.push_back(candidate.id);
      }
    }
    std::sort(result.begin(), result.end());
    return result;
  }

  void addGrievance(u64 id, const std::string& text, int targetKingdom, int year,
                    f32 weight) {
    Family* target = mutableFamily(id);
    if (target == nullptr) {
      return;
    }
    Grievance grievance;
    grievance.text = text;
    grievance.targetKingdom = targetKingdom;
    grievance.year = year;
    grievance.weight = std::max(0.f, weight);
    target->grievances.push_back(std::move(grievance));
  }

  Diplomacy& diplomacy() { return diplomacy_; }
  const Diplomacy& diplomacy() const { return diplomacy_; }

  // Save/load accessors. The map is the same registry used by family(),
  // assignOffice() and the kingdom aggregation helpers.
  std::unordered_map<u64, Family>& families() { return families_; }
  const std::unordered_map<u64, Family>& families() const { return families_; }

  void setSeed(unsigned seed) {
    seed_ = seed;
    rng_ = pol_detail::SplitMix64(static_cast<u64>(seed));
    yearAccum_ = 0.f;
  }

  unsigned seed() const { return seed_; }

 private:
  Family* mutableFamily(u64 id) {
    const auto it = families_.find(id);
    return it == families_.end() ? nullptr : &it->second;
  }

  Kingdom* mutableKingdom(u64 id) {
    for (Kingdom& kingdom : kingdoms_) {
      if (kingdom.id == id) {
        return &kingdom;
      }
    }
    return nullptr;
  }

  KingdomMetrics metricsFor(u64 kingdomId) const {
    const auto it = lastMetrics_.find(kingdomId);
    return it == lastMetrics_.end() ? pol_detail::defaultMetrics() : it->second;
  }

  void stepYear(const std::unordered_map<u64, KingdomMetrics>& metrics) {
    const std::size_t count = kingdoms_.size();
    for (std::size_t i = 0; i < count; ++i) {
      Kingdom& k = kingdoms_[i];
      if (!k.alive) {
        continue;
      }
      const auto found = metrics.find(k.id);
      const KingdomMetrics raw =
          found == metrics.end() ? pol_detail::defaultMetrics() : found->second;
      const auto families = pol_detail::collectFamilies(k.id, families_);
      const auto offices = pol_detail::summarizeOffices(k.id, families_);

      // Office effects are folded into the aggregated metrics.
      const f32 food = pol_detail::clamp01(raw.foodSecurity +
                                           0.03f * offices.governors);
      const f32 tax = pol_detail::clamp01(raw.taxBurden -
                                          0.02f * offices.chancellors);
      const f32 war = pol_detail::clamp01(raw.warExhaustion -
                                          0.03f * offices.generals);
      KingdomMetrics effective = raw;
      effective.foodSecurity = food;
      effective.taxBurden = tax;
      effective.warExhaustion = war;

      const f32 income = 10.f * (1.f + pol_detail::clamp01(k.taxRate)) *
                         (0.5f + 0.5f * food) *
                         (1.f + 0.05f * offices.chancellors);
      const f32 upkeep = 6.f * (0.5f + pol_detail::clamp01(k.militaryBudget)) +
                         2.f * war;
      const f32 jitter = (rng_.unit() - 0.5f) * 0.8f;
      k.treasury = std::max(0.f, k.treasury + income - upkeep + jitter);

      k.prestige = std::clamp(
          k.prestige + 0.4f * (effective.victories - effective.defeats) -
              0.2f * pol_detail::clamp01(raw.corruption) +
              0.1f * (rng_.unit() - 0.5f),
          0.f, 100.f);

      const f32 average =
          pol_detail::averageSatisfaction(k, families, offices, effective);
      const Family* ruler = family(k.rulerFamily);
      const f32 rulerPrestige = ruler != nullptr ? ruler->prestige : k.prestige;
      const f32 target =
          pol_detail::legitimacyTarget(k, effective, average, rulerPrestige);
      k.legitimacy = pol_detail::clamp01(
          k.legitimacy + 0.08f * (target - k.legitimacy) +
          (rng_.unit() - 0.5f) * 0.004f);

      if (k.vassal) {
        Kingdom* overlord = mutableKingdom(k.overlord);
        if (overlord == nullptr || !overlord->alive || overlord->id == k.id) {
          k.vassal = false;
          k.overlord = 0;
        } else if (k.vassalLoyalty < 0.25f) {
          k.vassal = false;
          k.overlord = 0;
          k.inRebellion = true;
          k.legitimacy = pol_detail::clamp01(k.legitimacy - 0.20f);
        } else {
          const f32 tribute =
              std::min(k.treasury, 2.f + 8.f * pol_detail::clamp01(k.taxRate));
          k.treasury -= tribute;
          overlord->treasury += tribute;
          const f32 loyaltyDelta =
              0.02f * overlord->legitimacy -
              0.02f - 0.05f * (average < 0.4f ? 1.f : 0.f);
          k.vassalLoyalty = pol_detail::clamp01(k.vassalLoyalty + loyaltyDelta);
        }
      }
    }
  }

  unsigned seed_ = 1337u;
  pol_detail::SplitMix64 rng_;
  u64 nextFamilyId_ = 1;
  u64 nextKingdomId_ = 1;
  f32 yearAccum_ = 0.f;
  std::unordered_map<u64, Family> families_;  // stable references for callers
  std::vector<Kingdom> kingdoms_;   // exposed by kingdoms()
  std::unordered_map<u64, KingdomMetrics> lastMetrics_;
  Diplomacy diplomacy_;
};

}  // namespace tf

#endif  // TERRAFORGE_POL_POLITICSSIM_HPP
