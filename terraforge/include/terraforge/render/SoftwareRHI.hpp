#ifndef TERRAFORGE_RENDER_SOFTWARERHI_HPP
#define TERRAFORGE_RENDER_SOFTWARERHI_HPP

#include "terraforge/render/RHI.hpp"

namespace tf {

// Headless backend: the frame simply remains in memory (e.g. for PNG export).
class SoftwareRHI : public IRHI {
 public:
  void present(const Framebuffer& fb) override;
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_SOFTWARERHI_HPP
