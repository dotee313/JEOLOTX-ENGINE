#ifndef TERRAFORGE_SIM_RNG_HPP
#define TERRAFORGE_SIM_RNG_HPP

#include "terraforge/core/Types.hpp"

namespace tf {

// Deterministic splitmix64 generator. All state is local to the instance:
// no global randomness, no clock, no rand().
class Rng {
 public:
  explicit Rng(u64 seed) : state_(seed) {}

  u64 next() noexcept {
    u64 z = (state_ += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }

  // Uniform in [0, 1). Uses the high 24 bits, which map exactly onto float.
  f32 unit() noexcept {
    return static_cast<f32>(next() >> 40) * (1.f / 16777216.f);
  }

  // Uniform integer in [lo, hi). Degenerate ranges return lo.
  int range(int lo, int hi) noexcept {
    if (hi <= lo) {
      return lo;
    }
    const u64 span = static_cast<u64>(hi) - static_cast<u64>(lo);
    return lo + static_cast<int>(next() % span);
  }

 private:
  u64 state_;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_RNG_HPP
