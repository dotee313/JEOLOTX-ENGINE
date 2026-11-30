#ifndef TERRAFORGE_POL_IDEOLOGY_HPP
#define TERRAFORGE_POL_IDEOLOGY_HPP

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "terraforge/core/Types.hpp"

namespace tf {

// Each axis runs from -1 (left pole) to +1 (right pole).
struct Ideology {
  f32 authoritarian = 0.f;   // -1 libertarian .. +1 authoritarian
  f32 militarist = 0.f;      // -1 pacifist .. +1 militarist
  f32 traditionalist = 0.f;  // -1 progressive .. +1 traditionalist
};

struct Grievance {
  std::string text;
  int targetKingdom = -1;
  int year = 0;
  f32 weight = 1.f;
};

namespace pol_detail {

inline f32 clamp01(f32 value) {
  if (!std::isfinite(value)) {
    return 0.f;
  }
  return std::clamp(value, 0.f, 1.f);
}

inline f32 clampAxis(f32 value) {
  if (!std::isfinite(value)) {
    return 0.f;
  }
  return std::clamp(value, -1.f, 1.f);
}

// 1 for identical ideologies, 0 for opposite poles on all three axes.
inline f32 ideologySimilarity(const Ideology& a, const Ideology& b) {
  const f32 diff = std::abs(clampAxis(a.authoritarian) - clampAxis(b.authoritarian)) +
                   std::abs(clampAxis(a.militarist) - clampAxis(b.militarist)) +
                   std::abs(clampAxis(a.traditionalist) - clampAxis(b.traditionalist));
  return clamp01(1.f - diff / 3.f);
}

}  // namespace pol_detail

}  // namespace tf

#endif  // TERRAFORGE_POL_IDEOLOGY_HPP
