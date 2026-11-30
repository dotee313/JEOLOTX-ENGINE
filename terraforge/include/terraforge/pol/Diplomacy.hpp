#ifndef TERRAFORGE_POL_DIPLOMACY_HPP
#define TERRAFORGE_POL_DIPLOMACY_HPP

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/pol/Ideology.hpp"
#include "terraforge/pol/Kingdom.hpp"

namespace tf {

enum class Casus : u8 { BorderIncident = 0, Insult = 1, TreatyViolation = 2,
                        Religious = 3, Liberation = 4 };

struct Relations {
  f32 trust = 0.5f, fear = 0.1f, respect = 0.5f;
  bool atWar = false;
};

class Diplomacy {
 public:
  // Relations are mutual: (a,b) and (b,a) address the same node. std::map
  // nodes keep references stable and give a deterministic iteration order.
  Relations& relation(u64 a, u64 b) { return relations_[key(a, b)]; }

  const Relations* relation(u64 a, u64 b) const {
    const auto it = relations_.find(key(a, b));
    return it == relations_.end() ? nullptr : &it->second;
  }

  // Direct access for serialization; keys are the canonical (min,max) pairs.
  const std::map<std::pair<u64, u64>, Relations>& allRelations() const {
    return relations_;
  }
  std::map<std::pair<u64, u64>, Relations>& allRelations() {
    return relations_;
  }

  void addCasus(u64 a, u64 b, Casus type, int year) {
    if (a == b) {
      return;
    }
    casus_.push_back(CasusRecord{key(a, b), type, year});
  }

  bool hasCasus(u64 a, u64 b) const {
    if (a == b) {
      return false;
    }
    const std::pair<u64, u64> wanted = key(a, b);
    for (const CasusRecord& record : casus_) {
      if (record.pair == wanted) {
        return true;
      }
    }
    return false;
  }

  // Returns true if war started. An unprovoked war hurts the aggressor's
  // legitimacy and makes other powers wary of coalition-building.
  bool declareWar(u64 a, u64 b, Kingdom& ka, Kingdom& kb) {
    if (a == b || !ka.alive || !kb.alive) {
      return false;
    }
    Relations& rel = relation(a, b);
    if (rel.atWar) {
      return false;
    }

    const bool justified = hasCasus(a, b);
    rel.atWar = true;
    rel.trust = pol_detail::clamp01(rel.trust - (justified ? 0.05f : 0.30f));
    rel.fear = pol_detail::clamp01(rel.fear + (justified ? 0.20f : 0.35f));
    rel.respect = pol_detail::clamp01(rel.respect + (justified ? 0.05f : -0.10f));
    ++wars_[a];
    if (!justified) {
      ++unjustWars_[a];
      ka.legitimacy = pol_detail::clamp01(ka.legitimacy - 0.18f);
    }
    return true;
  }

  void makePeace(u64 a, u64 b) {
    Relations& rel = relation(a, b);
    if (!rel.atWar) {
      return;
    }
    rel.atWar = false;
    rel.trust = pol_detail::clamp01(rel.trust - 0.03f);
    rel.fear = pol_detail::clamp01(rel.fear - 0.15f);
    rel.respect = pol_detail::clamp01(rel.respect + 0.02f);
  }

  f32 coalitionRisk(u64 aggressor) const {
    f32 fear = 0.f;
    for (const auto& entry : relations_) {
      if (entry.first.first == aggressor || entry.first.second == aggressor) {
        fear = std::max(fear, entry.second.fear);
      }
    }
    const int wars = countFor(wars_, aggressor);
    const int unjust = countFor(unjustWars_, aggressor);
    return pol_detail::clamp01(0.10f * static_cast<f32>(wars) +
                               0.22f * static_cast<f32>(unjust) +
                               0.22f * fear);
  }

 private:
  struct CasusRecord {
    std::pair<u64, u64> pair;
    Casus type;
    int year;
  };

  static std::pair<u64, u64> key(u64 a, u64 b) {
    return a <= b ? std::make_pair(a, b) : std::make_pair(b, a);
  }

  static int countFor(const std::map<u64, int>& counts, u64 id) {
    const auto it = counts.find(id);
    return it == counts.end() ? 0 : it->second;
  }

  std::map<std::pair<u64, u64>, Relations> relations_;
  std::vector<CasusRecord> casus_;
  std::map<u64, int> wars_;
  std::map<u64, int> unjustWars_;
};

}  // namespace tf

#endif  // TERRAFORGE_POL_DIPLOMACY_HPP
