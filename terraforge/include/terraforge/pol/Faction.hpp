#ifndef TERRAFORGE_POL_FACTION_HPP
#define TERRAFORGE_POL_FACTION_HPP

#include <cctype>
#include <string>
#include <vector>

#include "terraforge/pol/Ideology.hpp"

namespace tf {

struct Family {
  u64 id = 0;
  std::string name;
  f32 wealth = 0.f, prestige = 0.f;
  Ideology ideology{};
  std::vector<Grievance> grievances;
  std::string office;
  u64 kingdom = 0;
};

namespace pol_detail {

inline std::string normalizeOffice(const std::string& office) {
  std::string out;
  out.reserve(office.size());
  for (const char ch : office) {
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
  }
  return out;
}

// Offices are behavioural modifiers; the original string stays on the Family.
struct OfficeSummary {
  int generals = 0;
  int chancellors = 0;
  int governors = 0;
  int holders = 0;
  int families = 0;
};

template <class FamilyContainer>
OfficeSummary summarizeOffices(u64 kingdomId, const FamilyContainer& families) {
  OfficeSummary summary;
  for (const auto& entry : families) {
    const Family& family = entry.second;
    if (family.kingdom != kingdomId) {
      continue;
    }
    ++summary.families;
    const std::string office = normalizeOffice(family.office);
    if (office == "general") {
      ++summary.generals;
      ++summary.holders;
    } else if (office == "chancellor") {
      ++summary.chancellors;
      ++summary.holders;
    } else if (office == "governor") {
      ++summary.governors;
      ++summary.holders;
    }
  }
  return summary;
}

}  // namespace pol_detail

}  // namespace tf

#endif  // TERRAFORGE_POL_FACTION_HPP
