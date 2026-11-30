#ifndef TERRAFORGE_RENDER_X11WINDOW_HPP
#define TERRAFORGE_RENDER_X11WINDOW_HPP

// Optional Xlib presentation backend. Only enabled when TF_ENABLE_X11 is set.
#ifdef TF_ENABLE_X11

#include <memory>

#include "terraforge/render/RHI.hpp"

namespace tf {

class X11Window : public IRHI {
 public:
  X11Window();
  ~X11Window() override;

  bool open(int w, int h, const char* title);
  void present(const Framebuffer& fb) override;
  void pollEvents();
  bool shouldClose() const;
  void close();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace tf

#endif  // TF_ENABLE_X11
#endif  // TERRAFORGE_RENDER_X11WINDOW_HPP
