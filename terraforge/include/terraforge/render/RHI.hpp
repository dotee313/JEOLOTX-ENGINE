#ifndef TERRAFORGE_RENDER_RHI_HPP
#define TERRAFORGE_RENDER_RHI_HPP

#include "terraforge/render/Framebuffer.hpp"

namespace tf {

// Minimal rendering interface: backends take a finished CPU framebuffer.
class IRHI {
 public:
  virtual ~IRHI() = default;
  virtual void present(const Framebuffer& fb) = 0;
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_RHI_HPP
