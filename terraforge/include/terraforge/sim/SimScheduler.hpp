#ifndef TERRAFORGE_SIM_SCHEDULER_HPP
#define TERRAFORGE_SIM_SCHEDULER_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "terraforge/core/Types.hpp"

namespace tf {

// Camera position in world tile coordinates. The owning chunk is
// floor(x / CHUNK_SIZE), floor(y / CHUNK_SIZE).
struct CameraFocus {
  f32 x = 0.f, y = 0.f;
};

// Deterministic, distance-based simulation LOD scheduler.
//
// Chunk periods (Chebyshev distance in chunks from the camera chunk):
//   <= 2 -> 1 (near), <= 5 -> 4 (mid), <= 10 -> 16 (far), else 64 (very far).
// Player attention forces period 1 for 256 calls to update().
class SimScheduler {
 public:
  explicit SimScheduler(int chunkCols, int chunkRows)
      : cols_(std::max(0, chunkCols)),
        rows_(std::max(0, chunkRows)),
        periods_(static_cast<std::size_t>(cols_) *
                 static_cast<std::size_t>(rows_), kVeryFar),
        attention_(periods_.size(), 0) {
    recomputeAll();
  }

  void update(const CameraFocus& focus) {
    // Attention is measured in calls to update(): age every active chunk once
    // and collect the ones whose override just expired.
    std::vector<int> expired;
    expired.reserve(active_.size());
    for (const int idx : active_) {
      std::uint16_t& remaining = attention_[idx];
      if (remaining > 0) {
        --remaining;
        if (remaining == 0) {
          expired.push_back(idx);
        }
      }
    }
    if (!expired.empty()) {
      active_.erase(std::remove_if(active_.begin(), active_.end(),
                                   [this](int idx) {
                                     return attention_[idx] == 0;
                                   }),
                    active_.end());
    }

    const int camX = chunkOf(focus.x);
    const int camY = chunkOf(focus.y);
    if (camX != camX_ || camY != camY_) {
      camX_ = camX;
      camY_ = camY;
      recomputeAll();  // full pass only when the camera chunk actually changes
    } else {
      for (const int idx : expired) {
        setPeriod(idx, basePeriod(idx % cols_, idx / cols_));
      }
    }
  }

  // Effective period of a chunk: 1, 4, 16 or 64. Out-of-range chunks are
  // reported as "very far"; shouldTick() always rejects them.
  int period(int cx, int cy) const {
    if (!inRange(cx, cy)) {
      return kVeryFar;
    }
    return periods_[static_cast<std::size_t>(cy) * cols_ + cx];
  }

  bool shouldTick(int cx, int cy, int tick) const {
    if (!inRange(cx, cy)) {
      return false;
    }
    return tick % period(cx, cy) == 0;
  }

  void setAttention(int cx, int cy) {
    if (!inRange(cx, cy)) {
      return;
    }
    const int idx = cy * cols_ + cx;
    if (attention_[idx] == 0) {
      active_.push_back(idx);
    }
    attention_[idx] = kAttentionTicks;
    setPeriod(idx, 1);
  }

  // Counts of currently classified chunks. farChunks() counts the period-16
  // bucket; very-far (period 64) chunks are a separate bucket.
  int nearChunks() const { return near_; }
  int farChunks() const { return far_; }

  void reset() {
    std::fill(attention_.begin(), attention_.end(), 0);
    active_.clear();
    camX_ = 0;
    camY_ = 0;
    recomputeAll();
  }

 private:
  static constexpr int kNear = 1;
  static constexpr int kMid = 4;
  static constexpr int kFar = 16;
  static constexpr int kVeryFar = 64;
  static constexpr std::uint16_t kAttentionTicks = 256;

  int cols_ = 0;
  int rows_ = 0;
  int camX_ = 0;
  int camY_ = 0;
  std::vector<int> periods_;
  std::vector<std::uint16_t> attention_;  // remaining update() calls, 0 = none
  std::vector<int> active_;               // indices with a nonzero countdown
  int near_ = 0;
  int mid_ = 0;
  int far_ = 0;
  int veryFar_ = 0;

  bool inRange(int cx, int cy) const {
    return cx >= 0 && cy >= 0 && cx < cols_ && cy < rows_;
  }

  static int chunkOf(f32 worldTile) {
    const double chunk =
        std::floor(static_cast<double>(worldTile) / CHUNK_SIZE);
    // Protect the int arithmetic from non-finite or extreme focus values.
    constexpr double kLimit = 1000000.0;
    if (!(chunk > -kLimit)) {
      return -1000000;
    }
    if (!(chunk < kLimit)) {
      return 1000000;
    }
    return static_cast<int>(chunk);
  }

  int basePeriod(int cx, int cy) const {
    const std::int64_t dx =
        static_cast<std::int64_t>(cx) - static_cast<std::int64_t>(camX_);
    const std::int64_t dy =
        static_cast<std::int64_t>(cy) - static_cast<std::int64_t>(camY_);
    const std::int64_t distance = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
    if (distance <= 2) {
      return kNear;
    }
    if (distance <= 5) {
      return kMid;
    }
    if (distance <= 10) {
      return kFar;
    }
    return kVeryFar;
  }

  void setPeriod(int idx, int next) {
    const int previous = periods_[idx];
    if (previous == next) {
      return;
    }
    --countRef(previous);
    ++countRef(next);
    periods_[idx] = next;
  }

  int& countRef(int p) {
    if (p == kNear) {
      return near_;
    }
    if (p == kMid) {
      return mid_;
    }
    if (p == kFar) {
      return far_;
    }
    return veryFar_;
  }

  void recomputeAll() {
    near_ = 0;
    mid_ = 0;
    far_ = 0;
    veryFar_ = 0;
    for (int cy = 0; cy < rows_; ++cy) {
      for (int cx = 0; cx < cols_; ++cx) {
        const int idx = cy * cols_ + cx;
        const int p = attention_[idx] > 0 ? kNear : basePeriod(cx, cy);
        periods_[idx] = p;
        ++countRef(p);
      }
    }
  }
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_SCHEDULER_HPP
