// TerraForge Milestone 0: generate a world, render it to a CPU framebuffer,
// optionally show it in an X11 window, and export a PNG preview.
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
};

void usage() {
  std::cout << "Usage: tf_tile_view [options]\n"
            << "  --width N    world tiles width (default 256)\n"
            << "  --height N   world tiles height (default 256)\n"
            << "  --scale N    pixels per tile (default 3)\n"
            << "  --seed N     generation seed (default 1337)\n"
            << "  --out FILE   PNG output path (default terraforge_m0.png)\n"
            << "  --headless   do not open a window\n"
            << "  --grid       draw 1px tile grid lines\n";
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
    } else if (arg == "--grid") {
      opt.grid = true;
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
    } else if (takeValue("--out", value)) {
      opt.out = value;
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

tf::u32 shade(tf::u32 color, float factor) {
  const auto scaled = [color, factor](int shift) {
    const float v = static_cast<float>((color >> shift) & 0xFFu) * factor;
    return static_cast<tf::u32>(std::clamp(std::lround(v), 0L, 255L));
  };
  return 0xFF000000u | (scaled(16) << 16) | (scaled(8) << 8) | scaled(0);
}

constexpr int biomeIndex(tf::Biome biome) { return static_cast<int>(biome); }

float weightOf(const tf::Tile& tile, tf::Biome biome) {
  const std::size_t index = static_cast<std::size_t>(biome);
  return index < std::size(tile.weights) ? tile.weights[index] : 0.f;
}

// Palette order matches tf::Biome:
// Ocean, Beach, Grass, Forest, Desert, Mountain, Snow, Wetland.
const tf::u32 kPalette[] = {
    makeArgb(18, 48, 92),     // Ocean: deep blue
    makeArgb(214, 196, 150),  // Beach: tan
    makeArgb(104, 152, 86),   // Grass: green
    makeArgb(46, 94, 56),     // Forest: darker green
    makeArgb(210, 182, 120),  // Desert: sandy
    makeArgb(118, 106, 96),   // Mountain: grey-brown
    makeArgb(232, 238, 244),  // Snow
    makeArgb(30, 90, 88),     // Wetland: dark teal
};

tf::u32 tileColor(const tf::Tile& tile) {
  const float e = std::clamp(tile.elevation, 0.f, 1.f);
  const float m = std::clamp(tile.moisture, 0.f, 1.f);

  tf::u32 color = kPalette[biomeIndex(tf::Biome::Grass)];
  if (e < 0.18f) {
    color = kPalette[biomeIndex(tf::Biome::Ocean)];
  } else if (e < 0.26f) {
    color = kPalette[biomeIndex(tf::Biome::Beach)];
  } else if (e > 0.80f) {
    color = kPalette[biomeIndex(tf::Biome::Mountain)];
  } else if (m > 0.80f && e < 0.45f) {
    color = kPalette[biomeIndex(tf::Biome::Wetland)];
  } else if (m > 0.66f) {
    color = kPalette[biomeIndex(tf::Biome::Forest)];
  } else if (m < 0.30f) {
    color = kPalette[biomeIndex(tf::Biome::Desert)];
  }

  // Continuous shading avoids flat, quantized tile colors.
  color = shade(color, 0.88f + 0.18f * e + 0.06f * (m - 0.5f));
  if (e > 0.80f) {
    const float snow = std::clamp((e - 0.80f) / 0.15f, 0.f, 1.f);
    color = mix(color, kPalette[biomeIndex(tf::Biome::Snow)], snow);
  }

  // Denser forest weight -> darker green canopy.
  const float forest = weightOf(tile, tf::Biome::Forest);
  if (forest > 0.15f) {
    color = shade(color, 1.f - 0.20f * forest);
  }

  // Blend the full biome-weight spectrum into the elevation/moisture base.
  float sum = 0.f;
  for (const float w : tile.weights) sum += w;
  if (sum > 0.f) {
    const std::size_t count = std::min(std::size(tile.weights), std::size(kPalette));
    float r = 0.f, g = 0.f, b = 0.f;
    for (std::size_t i = 0; i < count; ++i) {
      const float share = tile.weights[i] / sum;
      r += static_cast<float>((kPalette[i] >> 16) & 0xFFu) * share;
      g += static_cast<float>((kPalette[i] >> 8) & 0xFFu) * share;
      b += static_cast<float>(kPalette[i] & 0xFFu) * share;
    }
    color = mix(color, makeArgb(static_cast<int>(r), static_cast<int>(g),
                                static_cast<int>(b)), 0.35f);
  }

  // A light touch of the dominant biome (tile.terrain) keeps it recognizable.
  if (tile.terrain < std::size(kPalette)) {
    color = mix(color, kPalette[tile.terrain], 0.20f);
  }
  return color;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseOptions(argc, argv, opt)) return 1;

  tf::World world(opt.width, opt.height);
  world.generate(opt.seed);
  const int tileW = world.width();
  const int tileH = world.height();

  const int frameW = tileW * opt.scale;
  const int frameH = tileH * opt.scale;
  tf::Framebuffer fb(frameW, frameH);

  // One color per tile: elevation, moisture and blended biome weights.
  std::vector<tf::u32> tileColors(static_cast<std::size_t>(tileW) * tileH);
  for (int y = 0; y < tileH; ++y) {
    for (int x = 0; x < tileW; ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      tileColors[static_cast<std::size_t>(y) * tileW + x] =
          tile != nullptr ? tileColor(*tile) : kPalette[0];
    }
  }

  // Bilinear sampling of those weight-derived colors softens tile seams.
  for (int py = 0; py < frameH; ++py) {
    for (int px = 0; px < frameW; ++px) {
      const float fx = std::clamp((px + 0.5f) / opt.scale - 0.5f,
                                  0.f, static_cast<float>(tileW - 1));
      const float fy = std::clamp((py + 0.5f) / opt.scale - 0.5f,
                                  0.f, static_cast<float>(tileH - 1));
      const int x0 = static_cast<int>(std::floor(fx));
      const int y0 = static_cast<int>(std::floor(fy));
      const int x1 = std::min(x0 + 1, tileW - 1);
      const int y1 = std::min(y0 + 1, tileH - 1);
      const float tx = fx - static_cast<float>(x0);
      const float ty = fy - static_cast<float>(y0);
      const auto at = [&](int x, int y) {
        return tileColors[static_cast<std::size_t>(y) * tileW + x];
      };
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

  std::cout << "TerraForge Milestone 0\n"
            << "  seed: " << opt.seed << "\n"
            << "  world: " << tileW << "x" << tileH << " tiles\n"
            << "  chunks: " << world.chunkCount() << " (" << world.chunkCols()
            << "x" << world.chunkRows() << ")\n"
            << "  framebuffer: " << frameW << "x" << frameH << " px (scale "
            << opt.scale << ")\n";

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
  const std::string title = "TerraForge M0 - seed " + std::to_string(opt.seed);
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
