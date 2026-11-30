#ifdef TF_ENABLE_X11

#include "terraforge/render/X11Window.hpp"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <limits>

namespace tf {

struct X11Window::Impl {
  Display* display = nullptr;
  Window window = 0;
  GC gc = nullptr;
  XImage* image = nullptr;
  int width = 0;
  int height = 0;
  Atom wmDelete = 0;
  bool shouldClose = false;
  std::deque<int> keys;
};

namespace {

bool hostIsLittleEndian() {
  const u16 one = 1;
  return *reinterpret_cast<const u8*>(&one) == 1;
}

}  // namespace

X11Window::X11Window() = default;

X11Window::~X11Window() { close(); }

bool X11Window::open(int w, int h, const char* title) {
  close();
  if (w <= 0 || h <= 0) return false;

  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) return false;

  const int screen = DefaultScreen(display);
  if (DefaultDepth(display, screen) < 24) {
    XCloseDisplay(display);
    return false;  // 32-bpp RGBA upload needs a TrueColor-ish screen.
  }

  const Window root = RootWindow(display, screen);
  Window window = XCreateSimpleWindow(display, root, 16, 16,
                                      static_cast<unsigned>(w),
                                      static_cast<unsigned>(h), 0,
                                      BlackPixel(display, screen),
                                      WhitePixel(display, screen));
  if (window == 0) {
    XCloseDisplay(display);
    return false;
  }

  XStoreName(display, window, title != nullptr ? title : "TerraForge");
  Atom wmDelete = XInternAtom(display, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(display, window, &wmDelete, 1);
  XSelectInput(display, window,
               ExposureMask | KeyPressMask | StructureNotifyMask | FocusChangeMask);

  GC gc = XCreateGC(display, window, 0, nullptr);
  if (gc == nullptr) {
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return false;
  }

  auto impl = std::make_unique<Impl>();
  impl->display = display;
  impl->window = window;
  impl->gc = gc;
  impl->width = w;
  impl->height = h;
  impl->wmDelete = wmDelete;
  impl_ = std::move(impl);

  XMapWindow(display, window);
  XFlush(display);
  return true;
}

void X11Window::present(const Framebuffer& fb) {
  Impl* p = impl_.get();
  if (p == nullptr || p->display == nullptr || p->window == 0) return;

  const int w = fb.width();
  const int h = fb.height();
  if (w <= 0 || h <= 0) return;

  if (p->image == nullptr || p->width != w || p->height != h) {
    if (p->image != nullptr) {
      XDestroyImage(p->image);  // also frees the image data buffer
      p->image = nullptr;
    }
    p->width = w;
    p->height = h;
    if (static_cast<std::size_t>(w) >
        (std::numeric_limits<std::size_t>::max)() /
            (static_cast<std::size_t>(h) * sizeof(u32))) {
      return;
    }
    // XDestroyImage releases this buffer with XFree, which is free().
    char* data = static_cast<char*>(
        std::calloc(static_cast<std::size_t>(w) * static_cast<std::size_t>(h),
                    sizeof(u32)));
    if (data == nullptr) return;

    const int screen = DefaultScreen(p->display);
    XImage* image = XCreateImage(
        p->display, DefaultVisual(p->display, screen),
        static_cast<unsigned>(DefaultDepth(p->display, screen)), ZPixmap, 0,
        data, static_cast<unsigned>(w), static_cast<unsigned>(h), 32,
        static_cast<int>(static_cast<std::size_t>(w) * sizeof(u32)));
    if (image == nullptr) {
      XFree(data);
      return;
    }
    image->bits_per_pixel = 32;
    image->byte_order = hostIsLittleEndian() ? LSBFirst : MSBFirst;
    image->red_mask = 0x00FF0000u;
    image->green_mask = 0x0000FF00u;
    image->blue_mask = 0x000000FFu;
    p->image = image;
  }

  // With the masks above, 0x00RRGGBB maps directly to the native pixel
  // layout on both little- and big-endian hosts (alpha is ignored).
  u32* dst = reinterpret_cast<u32*>(p->image->data);
  const std::vector<u32>& src = fb.pixels();
  const std::size_t count = std::min(src.size(),
                                     static_cast<std::size_t>(w) *
                                         static_cast<std::size_t>(h));
  for (std::size_t i = 0; i < count; ++i) {
    dst[i] = src[i] & 0x00FFFFFFu;
  }

  XPutImage(p->display, p->window, p->gc, p->image, 0, 0, 0, 0,
            static_cast<unsigned>(w), static_cast<unsigned>(h));
  XFlush(p->display);
}

void X11Window::pollEvents() {
  Impl* p = impl_.get();
  if (p == nullptr || p->display == nullptr) return;

  XEvent event;
  while (XPending(p->display) > 0) {
    XNextEvent(p->display, &event);
    switch (event.type) {
      case Expose:
        // The next present() redraws the whole framebuffer.
        break;
      case KeyPress: {
        const KeySym symbol = XLookupKeysym(&event.xkey, 0);
        if (symbol == XK_q) {
          p->shouldClose = true;
        } else {
          p->keys.push_back(static_cast<int>(symbol));
        }
        break;
      }
      case ClientMessage:
        if (event.xclient.format == 32 &&
            static_cast<Atom>(event.xclient.data.l[0]) == p->wmDelete) {
          p->shouldClose = true;
        }
        break;
      case DestroyNotify:
        p->shouldClose = true;
        break;
      default:
        break;
    }
  }
}

bool X11Window::popKey(int* keysym) {
  Impl* p = impl_.get();
  if (p == nullptr || p->keys.empty()) return false;
  if (keysym != nullptr) *keysym = p->keys.front();
  p->keys.pop_front();
  return true;
}

bool X11Window::shouldClose() const {
  return impl_ != nullptr && impl_->shouldClose;
}

void X11Window::close() {
  if (impl_ == nullptr) return;
  Impl& p = *impl_;
  if (p.display != nullptr) {
    if (p.image != nullptr) {
      XDestroyImage(p.image);
      p.image = nullptr;
    }
    if (p.gc != nullptr) {
      XFreeGC(p.display, p.gc);
      p.gc = nullptr;
    }
    if (p.window != 0) {
      XDestroyWindow(p.display, p.window);
      p.window = 0;
    }
    XCloseDisplay(p.display);
    p.display = nullptr;
  }
  impl_.reset();
}

}  // namespace tf

#endif  // TF_ENABLE_X11
