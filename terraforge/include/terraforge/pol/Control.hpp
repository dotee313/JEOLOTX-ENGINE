#ifndef TERRAFORGE_POL_CONTROL_HPP
#define TERRAFORGE_POL_CONTROL_HPP

// Milestone 5: per-kingdom control-strength fields. Every kingdom owns one
// float per tile; all updates are deterministic and bounds-safe.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "terraforge/core/World.hpp"

namespace tf {

class ControlField {
 public:
  ControlField(const World& world, int kingdomCount)
      : w_(std::max(0, world.width())),
        h_(std::max(0, world.height())),
        kingdomCount_(std::max(0, kingdomCount)),
        fields_(tileCount() * static_cast<std::size_t>(kingdomCount_), 0.f) {}

  int kingdomCount() const { return kingdomCount_; }
  int width() const { return w_; }
  int height() const { return h_; }

  f32 get(int kingdom, int tileIndex) const {
    if (kingdom < 0 || kingdom >= kingdomCount_ || tileIndex < 0 ||
        static_cast<std::size_t>(tileIndex) >= tileCount()) {
      return 0.f;
    }
    return fields_[static_cast<std::size_t>(kingdom) * tileCount() +
                   static_cast<std::size_t>(tileIndex)];
  }

  void set(int kingdom, int tileIndex, f32 value) {
    if (kingdom < 0 || kingdom >= kingdomCount_ || tileIndex < 0 ||
        static_cast<std::size_t>(tileIndex) >= tileCount() ||
        !std::isfinite(value)) {
      return;
    }
    fields_[static_cast<std::size_t>(kingdom) * tileCount() +
            static_cast<std::size_t>(tileIndex)] =
        std::clamp(value, 0.f, 1.f);
  }

  // Distance-decayed influence from a population centre. Nearby tiles get a
  // stronger value; existing control is never reduced by radiation.
  void radiate(int kingdom, f32 cx, f32 cy, f32 strength, f32 radiusTiles) {
    if (kingdom < 0 || kingdom >= kingdomCount_ ||
        !std::isfinite(cx) || !std::isfinite(cy) ||
        !std::isfinite(strength) || !std::isfinite(radiusTiles) ||
        strength <= 0.f) {
      return;
    }
    const f32 radius = std::max(0.5f, radiusTiles);
    const int reach = std::max(1, static_cast<int>(std::ceil(4.f * radius)));
    const int x0 = std::max(0, static_cast<int>(std::floor(cx)) - reach);
    const int x1 = std::min(w_ - 1, static_cast<int>(std::ceil(cx)) + reach);
    const int y0 = std::max(0, static_cast<int>(std::floor(cy)) - reach);
    const int y1 = std::min(h_ - 1, static_cast<int>(std::ceil(cy)) + reach);

    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        const f64 dx = static_cast<f64>(x) - static_cast<f64>(cx);
        const f64 dy = static_cast<f64>(y) - static_cast<f64>(cy);
        const f32 value = static_cast<f32>(
            static_cast<f64>(strength) * std::exp(-std::sqrt(dx * dx + dy * dy) /
                                                  static_cast<f64>(radius)));
        raise(kingdom, indexOf(x, y), value);
      }
    }
  }

  // An army projects a strong centre and weaker ortho/diagonal neighbours.
  void projectArmy(int kingdom, f32 x, f32 y, f32 strength) {
    if (kingdom < 0 || kingdom >= kingdomCount_ ||
        !std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(strength) || strength <= 0.f) {
      return;
    }
    const int cx = static_cast<int>(std::lround(x));
    const int cy = static_cast<int>(std::lround(y));
    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        const int nx = cx + dx;
        const int ny = cy + dy;
        if (nx < 0 || ny < 0 || nx >= w_ || ny >= h_) {
          continue;
        }
        const f32 weight = dx == 0 && dy == 0 ? 1.f
                           : dx == 0 || dy == 0 ? 0.6f
                                                : 0.35f;
        raise(kingdom, indexOf(nx, ny), strength * weight);
      }
    }
  }

  // Exponential relaxation of unmaintained control.
  void decay(f32 dt, f32 rate = 0.01f) {
    if (!std::isfinite(dt) || !std::isfinite(rate) || dt <= 0.f || rate <= 0.f) {
      return;
    }
    const f32 factor = std::exp(-rate * dt);
    for (f32& value : fields_) {
      value *= factor;
      if (value < 1e-6f) {
        value = 0.f;
      }
    }
  }

  // Dominant tiles slowly export culture to adjacent, less-controlled tiles.
  // Deltas are accumulated first so iteration order cannot influence a step.
  void culturalCreep(int kingdom, f32 dt, f32 rate = 0.02f) {
    if (kingdom < 0 || kingdom >= kingdomCount_ ||
        !std::isfinite(dt) || !std::isfinite(rate) || dt <= 0.f || rate <= 0.f) {
      return;
    }
    const std::size_t count = tileCount();
    std::vector<f32> delta(count, 0.f);
    for (int y = 0; y < h_; ++y) {
      for (int x = 0; x < w_; ++x) {
        const int here = indexOf(x, y);
        const f32 source = get(kingdom, here);
        if (source <= 0.05f || dominant(here) != kingdom) {
          continue;
        }
        for (int d = 0; d < 4; ++d) {
          const int nx = x + (d == 0 ? -1 : d == 1 ? 1 : 0);
          const int ny = y + (d == 2 ? -1 : d == 3 ? 1 : 0);
          if (nx < 0 || ny < 0 || nx >= w_ || ny >= h_) {
            continue;
          }
          const int there = indexOf(nx, ny);
          const f32 target = get(kingdom, there);
          // Keep a gap to the source so influence cannot flow back and
          // saturate the whole field in a few steps.
          const f32 ceiling = 0.8f * source;
          if (target >= ceiling) {
            continue;
          }
          const int holder = dominant(there);
          if (holder >= 0 && holder != kingdom) {
            continue;
          }
          delta[static_cast<std::size_t>(there)] +=
              std::min(ceiling - target,
                       std::min(0.25f, rate * dt * source * 0.35f));
        }
      }
    }
    for (std::size_t i = 0; i < count; ++i) {
      if (delta[i] > 0.f) {
        set(kingdom, static_cast<int>(i),
            fields_[static_cast<std::size_t>(kingdom) * count + i] + delta[i]);
      }
    }
  }

  // Tiles where at least two kingdoms exceed the threshold.
  std::vector<int> contested(f32 threshold = 0.2f) const {
    std::vector<int> result;
    if (!std::isfinite(threshold)) {
      return result;
    }
    for (int i = 0; i < static_cast<int>(tileCount()); ++i) {
      int above = 0;
      for (int k = 0; k < kingdomCount_; ++k) {
        if (get(k, i) > threshold) {
          ++above;
        }
      }
      if (above >= 2) {
        result.push_back(i);
      }
    }
    return result;
  }

  // Tiles where no kingdom exceeds the threshold.
  std::vector<int> frontier(f32 threshold = 0.3f) const {
    std::vector<int> result;
    if (!std::isfinite(threshold)) {
      return result;
    }
    for (int i = 0; i < static_cast<int>(tileCount()); ++i) {
      bool claimed = false;
      for (int k = 0; k < kingdomCount_; ++k) {
        if (get(k, i) > threshold) {
          claimed = true;
          break;
        }
      }
      if (!claimed) {
        result.push_back(i);
      }
    }
    return result;
  }

  int dominant(int tileIndex, f32* outStrength = nullptr) const {
    if (outStrength != nullptr) {
      *outStrength = 0.f;
    }
    if (tileIndex < 0 || static_cast<std::size_t>(tileIndex) >= tileCount()) {
      return -1;
    }
    int bestKingdom = -1;
    f32 best = 0.05f;  // strict threshold: control must exceed 0.05
    for (int k = 0; k < kingdomCount_; ++k) {
      const f32 value = get(k, tileIndex);
      if (value > best) {
        best = value;
        bestKingdom = k;
      }
    }
    if (outStrength != nullptr && bestKingdom >= 0) {
      *outStrength = best;
    }
    return bestKingdom;
  }

 private:
  std::size_t tileCount() const {
    return static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_);
  }

  int indexOf(int x, int y) const { return x + y * w_; }

  void raise(int kingdom, int tileIndex, f32 value) {
    if (kingdom < 0 || kingdom >= kingdomCount_ || tileIndex < 0 ||
        static_cast<std::size_t>(tileIndex) >= tileCount() ||
        !std::isfinite(value)) {
      return;
    }
    f32& slot = fields_[static_cast<std::size_t>(kingdom) * tileCount() +
                        static_cast<std::size_t>(tileIndex)];
    slot = std::max(slot, std::clamp(value, 0.f, 1.f));
  }

  int w_ = 0;
  int h_ = 0;
  int kingdomCount_ = 0;
  std::vector<f32> fields_;
};

}  // namespace tf

#endif  // TERRAFORGE_POL_CONTROL_HPP
