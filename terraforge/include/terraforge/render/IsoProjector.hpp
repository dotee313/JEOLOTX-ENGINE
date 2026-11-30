#ifndef TERRAFORGE_RENDER_ISOPROJECTOR_HPP
#define TERRAFORGE_RENDER_ISOPROJECTOR_HPP

// 2.5D isometric projection from tile coordinates plus elevation to pixels.

#include <cmath>

#include "terraforge/core/Types.hpp"

namespace tf {

class IsoProjector {
 public:
  IsoProjector(int originX, int originY, f32 tileW = 8.f, f32 tileH = 4.f,
               f32 heightScale = 6.f)
      : originX_(originX),
        originY_(originY),
        tileW_(tileW),
        tileH_(tileH),
        heightScale_(heightScale) {}

  Vec2i project(int x, int y, f32 elevation) const {
    const f32 sx = static_cast<f32>(originX_) +
                   static_cast<f32>(x - y) * tileW_ * 0.5f;
    const f32 sy = static_cast<f32>(originY_) +
                   static_cast<f32>(x + y) * tileH_ * 0.5f -
                   elevation * heightScale_;
    return Vec2i{static_cast<int>(std::lround(sx)),
                 static_cast<int>(std::lround(sy))};
  }

 private:
  int originX_ = 0;
  int originY_ = 0;
  f32 tileW_ = 8.f;
  f32 tileH_ = 4.f;
  f32 heightScale_ = 6.f;
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_ISOPROJECTOR_HPP
