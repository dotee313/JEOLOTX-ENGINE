// TerraForge Milestone 1: generate a world, render terrain with the
// TileRenderer, optionally show it in an X11 window, and export a PNG preview.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "terraforge/core/Tile.hpp"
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
  int width = 256;
  int height = 256;
  int scale = 3;
  unsigned seed = 1337;
  std::string out = "terraforge_m0.png";
  bool headless = false;
  bool grid = false;
  std::string terrain = "full";
  bool rivers = true;
  bool plates = false;
  bool shading = true;
  tf::f32 time = 0.25f;
  bool postFx = true;
  bool particles = false;
  bool mode25d = false;
};

void usage() {
  std::cout << "Usage: tf_tile_view [options]\n"
            << "  --width N    world tiles width (default 256)\n"
            << "  --height N   world tiles height (default 256)\n"
            << "  --scale N    pixels per tile (default 3)\n"
            << "  --seed N     generation seed (default 1337)\n"
            << "  --out FILE   PNG output path (default terraforge_m0.png)\n"
            << "  --headless   do not open a window\n"
            << "  --grid       draw 1px tile grid lines\n"
            << "  --terrain MODE  classic|full generation (default full)\n"
            << "  --rivers     draw rivers (default)\n"
            << "  --no-rivers  hide rivers\n"
            << "  --plates     tint plate boundaries\n"
            << "  --no-shading disable hillshade/AO for A/B comparison\n"
            << "  --time F     sun/animation phase 0..1 (default 0.25)\n"
            << "  --no-postfx  disable grade, vignette and bloom\n"
            << "  --particles  draw particles and HUD text in 2.5D mode\n"
            << "  --25d        use the isometric 2.5D renderer\n";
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

bool parseFloat(const std::string& text, double& value) {
  if (text.empty()) return false;
  try {
    std::size_t used = 0;
    value = std::stod(text, &used);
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
    double realNumber = 0.0;
    if (arg == "--help" || arg == "-h") {
      usage();
      return false;
    } else if (arg == "--headless") {
      opt.headless = true;
    } else if (arg == "--grid") {
      opt.grid = true;
    } else if (arg == "--rivers") {
      opt.rivers = true;
    } else if (arg == "--no-rivers") {
      opt.rivers = false;
    } else if (arg == "--plates") {
      opt.plates = true;
    } else if (arg == "--no-shading") {
      opt.shading = false;
    } else if (arg == "--no-postfx") {
      opt.postFx = false;
    } else if (arg == "--particles") {
      opt.particles = true;
    } else if (arg == "--25d") {
      opt.mode25d = true;
    } else if (takeValue("--width", value)) {
      if (!parseInt(value, number)) return false;
      opt.width = static_cast<int>(std::clamp<long long>(number, 1, 4096));
    } else if (takeValue("--height", value)) {
      if (!parseInt(value, number)) return false;
      opt.height = static_cast<int>(std::clamp<long long>(number, 1, 4096));
    } else if (takeValue("--scale", value)) {
      if (!parseInt(value, number)) return false;
      opt.scale = static_cast<int>(std::clamp<long long>(number, 1, 16));
    } else if (takeValue("--seed", value)) {
      if (!parseUInt(value, unsignedNumber)) return false;
      opt.seed = static_cast<unsigned>(unsignedNumber);
    } else if (takeValue("--time", value)) {
      if (!parseFloat(value, realNumber)) return false;
      opt.time = static_cast<tf::f32>(std::clamp(realNumber, 0.0, 1.0));
    } else if (takeValue("--out", value)) {
      opt.out = value;
    } else if (takeValue("--terrain", value)) {
      if (value != "classic" && value != "full") {
        std::cerr << "Invalid terrain mode: " << value << "\n";
        return false;
      }
      opt.terrain = value;
    } else {
      std::cerr << "Unknown argument: " << arg << "\n";
      return false;
    }
  }
  return true;
}

tf::u32 makeArgb(int r, int g, int b) {
  const auto clampByte = [](int v) {
    return static_cast<tf::u32>(std::clamp(v, 0, 255));
  };
  return 0xFF000000u | (clampByte(r) << 16) | (clampByte(g) << 8) | clampByte(b);
}

tf::u32 mix(tf::u32 a, tf::u32 b, float t) {
  t = std::clamp(t, 0.f, 1.f);
  const auto channelA = [a](int shift) {
    return static_cast<float>((a >> shift) & 0xFFu);
  };
  const auto channelB = [b](int shift) {
    return static_cast<float>((b >> shift) & 0xFFu);
  };
  const auto lerpByte = [&](int shift) {
    return static_cast<tf::u32>(std::lround(channelA(shift) * (1.f - t) +
                                             channelB(shift) * t));
  };
  return 0xFF000000u | (lerpByte(16) << 16) | (lerpByte(8) << 8) | lerpByte(0);
}

template <class T>
concept HasRiverField = requires(const T& t) { t.river; };

bool isRiverTile(const tf::Tile& tile) {
  if constexpr (HasRiverField<tf::Tile>) {
    return (static_cast<unsigned>(tile.river) & 1u) != 0u;
  } else {
    (void)tile;
    return false;
  }
}

int countRiverTiles(const tf::World& world) {
  int count = 0;
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if (tile != nullptr && isRiverTile(*tile)) ++count;
    }
  }
  return count;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseOptions(argc, argv, opt)) return 1;

  tf::World world(opt.width, opt.height);
  if (opt.terrain == "full") {
    tf::TerrainGenerator generator;
    generator.generate(world, opt.seed);
  } else {
    world.generate(opt.seed);
  }
  const tf::TileRenderer renderer;
  tf::ViewOptions view;
  view.rivers = opt.rivers;
  view.plates = opt.plates;
  view.shading = opt.shading;
  view.time = opt.time;
  view.postFx = opt.postFx;
  view.particles = opt.particles;
  view.mode25d = opt.mode25d;
  // At native scale the renderer can draw the grid itself; larger scales draw
  // it after upscaling below so lines stay exactly one pixel wide.
  view.grid = opt.grid && opt.scale == 1 && !opt.mode25d;
  const tf::Framebuffer native = opt.mode25d ? renderer.renderIso(world, view)
                                             : renderer.render(world, view);
  const int nativeW = native.width();
  const int nativeH = native.height();

  const int frameW = nativeW * opt.scale;
  const int frameH = nativeH * opt.scale;
  tf::Framebuffer fb(frameW, frameH);

  // Bilinear sampling of the native colours softens tile seams, while keeping
  // the centre tile dominant (the current visual softness).
  const auto& nativePixels = native.pixels();
  const auto at = [&](int x, int y) -> tf::u32 {
    const int cx = std::clamp(x, 0, nativeW - 1);
    const int cy = std::clamp(y, 0, nativeH - 1);
    return nativePixels[static_cast<std::size_t>(cy) * static_cast<std::size_t>(nativeW) +
                        static_cast<std::size_t>(cx)];
  };
  for (int py = 0; py < frameH; ++py) {
    for (int px = 0; px < frameW; ++px) {
      const float fx = std::clamp((px + 0.5f) / opt.scale - 0.5f,
                                  0.f, static_cast<float>(nativeW - 1));
      const float fy = std::clamp((py + 0.5f) / opt.scale - 0.5f,
                                  0.f, static_cast<float>(nativeH - 1));
      const int x0 = static_cast<int>(std::floor(fx));
      const int y0 = static_cast<int>(std::floor(fy));
      const int x1 = std::min(x0 + 1, nativeW - 1);
      const int y1 = std::min(y0 + 1, nativeH - 1);
      const float tx = fx - static_cast<float>(x0);
      const float ty = fy - static_cast<float>(y0);
      const tf::u32 center = at(x0, y0);
      const tf::u32 softened = mix(mix(at(x0, y0), at(x1, y0), tx),
                                   mix(at(x0, y1), at(x1, y1), tx), ty);
      fb.set(px, py, mix(center, softened, 0.65f));
    }
  }

  if (opt.grid && opt.scale > 1) {
    const tf::u32 gridColor = makeArgb(38, 42, 46);
    for (int x = 0; x < frameW; x += opt.scale) {
      fb.rect(x, 0, 1, frameH, gridColor);
    }
    for (int y = 0; y < frameH; y += opt.scale) {
      fb.rect(0, y, frameW, 1, gridColor);
    }
  }

  const int riverTiles = countRiverTiles(world);
  std::cout << "TerraForge Milestone 1\n"
            << "  seed: " << opt.seed << "\n"
            << "  terrain: " << opt.terrain << "\n"
            << "  world: " << world.width() << "x" << world.height()
            << " tiles\n"
            << "  chunks: " << world.chunkCount() << " (" << world.chunkCols()
            << "x" << world.chunkRows() << ")\n"
            << "  framebuffer: " << frameW << "x" << frameH << " px (scale "
            << opt.scale << ")\n"
            << "  rivers: " << riverTiles << " tiles\n"
            << "  shading: " << (opt.shading ? "on" : "off") << "\n"
            << "  sun phase: " << opt.time << "\n"
            << "  mode: " << (opt.mode25d ? "25d isometric" : "top-down")
            << "\n"
            << "  post fx: " << (opt.postFx ? "on" : "off") << "\n";

  tf::SoftwareRHI software;
  software.present(fb);  // headless backend: frame stays in memory

  if (!opt.out.empty()) {
    if (!fb.writePng(opt.out)) {
      std::cerr << "Failed to write PNG: " << opt.out << "\n";
      return 2;
    }
    std::cout << "  png: " << opt.out << "\n";
  }

  if (opt.headless) {
    return 0;
  }

#ifdef TF_ENABLE_X11
  tf::X11Window window;
  const std::string title = std::string("TerraForge ") +
                            (opt.mode25d ? "M2 25D" : "M1") + " - seed " +
                            std::to_string(opt.seed);
  if (window.open(frameW, frameH, title.c_str())) {
    tf::IRHI* rhi = &window;
    while (!window.shouldClose()) {
      rhi->present(fb);
      window.pollEvents();
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    window.close();
  } else {
    std::cout << "  window: X11 unavailable (headless fallback)\n";
  }
#else
  std::cout << "  window: disabled at build time (headless fallback)\n";
#endif
  return 0;
}
