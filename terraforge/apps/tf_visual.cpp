// TerraForge Milestone 2: deterministic visual showcase.
// Renders four day phases plus one isometric frame, writes PNGs, and can cycle
// the phases in an X11 window at roughly 15 FPS when a display is available.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/SoftwareRHI.hpp"
#include "terraforge/render/TileRenderer.hpp"
#include "terraforge/terrain/TerrainGenerator.hpp"

#ifdef TF_ENABLE_X11
#include "terraforge/render/X11Window.hpp"
#endif

namespace {

struct Options {
  int width = 128;
  int height = 128;
  int scale = 1;
  unsigned seed = 1337;
  std::string prefix = "terraforge_m2_";
  bool headless = false;
};

struct Phase {
  const char* name;
  tf::f32 time;
};

constexpr Phase kPhases[] = {{"dawn", 0.25f},
                             {"noon", 0.50f},
                             {"dusk", 0.75f},
                             {"night", 0.90f}};

void usage() {
  std::cout << "Usage: tf_visual [options]\n"
            << "  --seed N         generation seed (default 1337)\n"
            << "  --out-prefix P   PNG prefix (default terraforge_m2_)\n"
            << "  --scale N        pixels per source pixel (default 1)\n"
            << "  --headless       write PNGs only\n"
            << "  --width N        world width in tiles (default 128)\n"
            << "  --height N       world height in tiles (default 128)\n";
}

bool parseInt(const std::string& text, long long& value) {
  if (text.empty()) return false;
  try {
    std::size_t used = 0;
    value = std::stoll(text, &used, 10);
    return used == text.size();
  } catch (...) {
    return false;
  }
}

bool parseUInt(const std::string& text, unsigned long long& value) {
  if (text.empty()) return false;
  try {
    std::size_t used = 0;
    value = std::stoull(text, &used, 10);
    return used == text.size();
  } catch (...) {
    return false;
  }
}

bool parseOptions(int argc, char** argv, Options& opt) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto takeValue = [&](const char* flag, std::string& out) {
      const std::string prefix = std::string(flag) + "=";
      if (arg.rfind(prefix, 0) == 0) {
        out = arg.substr(prefix.size());
        return true;
      }
      if (arg == flag) {
        if (i + 1 >= argc) return false;
        out = argv[++i];
        return true;
      }
      return false;
    };

    std::string value;
    long long number = 0;
    unsigned long long unsignedNumber = 0;
    if (arg == "--help" || arg == "-h") {
      usage();
      return false;
    } else if (arg == "--headless") {
      opt.headless = true;
    } else if (takeValue("--seed", value)) {
      if (!parseUInt(value, unsignedNumber)) return false;
      opt.seed = static_cast<unsigned>(unsignedNumber);
    } else if (takeValue("--out-prefix", value)) {
      opt.prefix = value;
    } else if (takeValue("--scale", value)) {
      if (!parseInt(value, number)) return false;
      opt.scale = static_cast<int>(std::clamp<long long>(number, 1, 16));
    } else if (takeValue("--width", value)) {
      if (!parseInt(value, number)) return false;
      opt.width = static_cast<int>(std::clamp<long long>(number, 1, 4096));
    } else if (takeValue("--height", value)) {
      if (!parseInt(value, number)) return false;
      opt.height = static_cast<int>(std::clamp<long long>(number, 1, 4096));
    } else {
      std::cerr << "Unknown argument: " << arg << "\n";
      return false;
    }
  }
  return true;
}

tf::u32 mix(tf::u32 a, tf::u32 b, float t) {
  t = std::clamp(t, 0.f, 1.f);
  const auto channel = [](tf::u32 c, int shift) {
    return static_cast<float>((c >> shift) & 0xFFu);
  };
  const auto lerpByte = [&](int shift) {
    return static_cast<tf::u32>(std::lround(channel(a, shift) * (1.f - t) +
                                             channel(b, shift) * t));
  };
  return 0xFF000000u | (lerpByte(16) << 16) | (lerpByte(8) << 8) | lerpByte(0);
}

tf::Framebuffer upscale(const tf::Framebuffer& native, int scale) {
  const int w = native.width();
  const int h = native.height();
  const int frameW = std::max(1, w * scale);
  const int frameH = std::max(1, h * scale);
  tf::Framebuffer fb(frameW, frameH);
  const auto& pixels = native.pixels();
  const auto at = [&](int x, int y) -> tf::u32 {
    const int cx = std::clamp(x, 0, w - 1);
    const int cy = std::clamp(y, 0, h - 1);
    return pixels[static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) +
                  static_cast<std::size_t>(cx)];
  };

  for (int py = 0; py < frameH; ++py) {
    for (int px = 0; px < frameW; ++px) {
      const float fx = std::clamp((px + 0.5f) / scale - 0.5f, 0.f,
                                  static_cast<float>(w - 1));
      const float fy = std::clamp((py + 0.5f) / scale - 0.5f, 0.f,
                                  static_cast<float>(h - 1));
      const int x0 = static_cast<int>(std::floor(fx));
      const int y0 = static_cast<int>(std::floor(fy));
      const int x1 = std::min(x0 + 1, w - 1);
      const int y1 = std::min(y0 + 1, h - 1);
      const float tx = fx - static_cast<float>(x0);
      const float ty = fy - static_cast<float>(y0);
      const tf::u32 center = at(x0, y0);
      const tf::u32 softened = mix(mix(at(x0, y0), at(x1, y0), tx),
                                   mix(at(x0, y1), at(x1, y1), tx), ty);
      fb.set(px, py, mix(center, softened, 0.65f));
    }
  }
  return fb;
}

bool writeFrame(const tf::Framebuffer& fb, const std::string& path) {
  if (!fb.writePng(path)) {
    std::cerr << "Failed to write PNG: " << path << "\n";
    return false;
  }
  std::cout << "wrote " << path << " (" << fb.width() << "x" << fb.height()
            << " px)\n";
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseOptions(argc, argv, opt)) return 1;

  tf::World world(opt.width, opt.height);
  tf::TerrainGenerator().generate(world, opt.seed);

  tf::ViewOptions view;
  view.rivers = true;
  view.shading = true;
  view.postFx = true;

  const tf::TileRenderer renderer;
  tf::SoftwareRHI software;
  std::vector<tf::Framebuffer> frames;
  frames.reserve(std::size(kPhases));
  std::vector<std::string> written;

  for (const Phase& phase : kPhases) {
    view.time = phase.time;
    view.mode25d = false;
    const tf::Framebuffer fb = upscale(renderer.render(world, view), opt.scale);
    frames.push_back(fb);
    software.present(fb);
    const std::string path = opt.prefix + phase.name + ".png";
    if (!writeFrame(fb, path)) return 2;
    written.push_back(path);
  }

  // Fifth frame: isometric beauty shot with particles and HUD text.
  view.time = 0.5f;
  view.mode25d = true;
  view.particles = true;
  const tf::Framebuffer isoFrame =
      upscale(renderer.renderIso(world, view), opt.scale);
  software.present(isoFrame);
  const std::string isoPath = opt.prefix + "iso25d.png";
  if (!writeFrame(isoFrame, isoPath)) return 2;
  written.push_back(isoPath);

  std::cout << "wrote " << written.size() << " PNGs (seed " << opt.seed
            << ", scale " << opt.scale << ")\n";

  if (!opt.headless) {
#ifdef TF_ENABLE_X11
    tf::X11Window window;
    const std::string title = "TerraForge M2 - Visual Phases";
    if (window.open(frames.front().width(), frames.front().height(),
                    title.c_str())) {
      tf::IRHI* rhi = &window;
      std::size_t index = 0;
      while (!window.shouldClose()) {
        rhi->present(frames[index % frames.size()]);
        window.pollEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(66));
        ++index;
      }
      window.close();
    } else {
      std::cout << "window: X11 unavailable (headless fallback)\n";
    }
#else
    std::cout << "window: disabled at build time (headless fallback)\n";
#endif
  }
  return 0;
}
