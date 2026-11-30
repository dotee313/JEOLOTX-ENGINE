#include "terraforge/render/SoftwareRHI.hpp"

namespace tf {

void SoftwareRHI::present(const Framebuffer& fb) {
  // No display is attached; the framebuffer itself is the final output.
  (void)fb;
}

}  // namespace tf
