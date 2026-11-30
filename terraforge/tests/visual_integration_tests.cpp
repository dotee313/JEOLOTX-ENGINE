// Standalone Milestone 2 renderer integration checks.
// Build: g++ -std=c++20 -O2 -I include tests/visual_integration_tests.cpp
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/TileRenderer.hpp"
#include "terraforge/terrain/TerrainGenerator.hpp"

static int failures = 0;

#define CHECK(condition)                                                        \
  do {                                                                          \
    if (condition) {                                                            \
      std::cout << "PASS: " #condition "\n";                                    \
    } else {                                                                    \
      std::cerr << "FAIL: " #condition " (line " << __LINE__ << ")\n";          \
      ++failures;                                                               \
    }                                                                           \
  } while (false)

namespace {

std::size_t countDifferences(const tf::Framebuffer& a,
                             const tf::Framebuffer& b) {
  if (a.width() != b.width() || a.height() != b.height()) {
    return static_cast<std::size_t>(-1);
  }
  std::size_t differences = 0;
  for (std::size_t i = 0; i < a.pixels().size(); ++i) {
    if (a.pixels()[i] != b.pixels()[i]) ++differences;
  }
  return differences;
}

double meanBrightness(const tf::Framebuffer& fb) {
  if (fb.pixels().empty()) return 0.0;
  double sum = 0.0;
  for (const tf::u32 pixel : fb.pixels()) {
    sum += static_cast<double>((pixel >> 16) & 0xFFu) +
           static_cast<double>((pixel >> 8) & 0xFFu) +
           static_cast<double>(pixel & 0xFFu);
  }
  return sum / (3.0 * static_cast<double>(fb.pixels().size()));
}

bool boundsSafe(const tf::Framebuffer& fb) {
  if (fb.width() <= 0 || fb.height() <= 0) return false;
  if (fb.pixels().size() !=
      static_cast<std::size_t>(fb.width()) * static_cast<std::size_t>(fb.height())) {
    return false;
  }
  for (const tf::u32 pixel : fb.pixels()) {
    if ((pixel & 0xFF000000u) != 0xFF000000u) return false;
  }
  return true;
}

tf::World makeWorld() {
  tf::World world(64, 64);
  tf::TerrainGenerator().generate(world, 1337u);
  return world;
}

void testShadingAndPostFx() {
  const tf::World world = makeWorld();
  const tf::TileRenderer renderer;

  tf::ViewOptions full;
  full.time = 0.5f;
  full.shading = true;
  full.postFx = true;
  tf::ViewOptions plain;
  plain.time = 0.5f;
  plain.shading = false;
  plain.postFx = false;

  const tf::Framebuffer lit = renderer.render(world, full);
  const tf::Framebuffer flat = renderer.render(world, plain);
  CHECK(lit.width() == world.width() && lit.height() == world.height());
  CHECK(countDifferences(lit, flat) > 100u);
  CHECK(boundsSafe(lit) && boundsSafe(flat));
}

void testDayPhases() {
  const tf::World world = makeWorld();
  const tf::TileRenderer renderer;

  tf::ViewOptions view;
  view.time = 0.25f;
  const tf::Framebuffer dawn = renderer.render(world, view);
  view.time = 0.50f;
  const tf::Framebuffer noon = renderer.render(world, view);
  view.time = 0.90f;
  const tf::Framebuffer night = renderer.render(world, view);

  CHECK(countDifferences(dawn, noon) > 100u);
  CHECK(meanBrightness(night) < meanBrightness(noon));
  CHECK(meanBrightness(night) < meanBrightness(dawn));
}

void testIsoMode() {
  tf::World world = makeWorld();
  // Exercise the projection extremes as well as ordinary terrain.
  for (int y = 0; y < world.height(); y += 7) {
    tf::Tile* tile = world.tileAt(y % world.width(), y);
    if (tile != nullptr) tile->elevation = (y % 2 == 0) ? 1.f : 0.f;
  }
  const tf::TileRenderer renderer;
  tf::ViewOptions view;
  view.time = 0.5f;

  const tf::Framebuffer native = renderer.render(world, view);
  const tf::Framebuffer iso = renderer.renderIso(world, view);
  CHECK(native.width() != iso.width() || native.height() != iso.height());
  CHECK(iso.width() > native.width() && iso.height() > native.height());
  CHECK(boundsSafe(native) && boundsSafe(iso));
}

void testParticles() {
  const tf::World world = makeWorld();
  const tf::TileRenderer renderer;

  tf::ViewOptions view;
  view.time = 0.5f;
  view.mode25d = true;
  view.particles = false;
  const tf::Framebuffer withoutParticles = renderer.renderIso(world, view);
  view.particles = true;
  const tf::Framebuffer withParticles = renderer.renderIso(world, view);

  CHECK(countDifferences(withParticles, withoutParticles) > 10u);
  CHECK(boundsSafe(withParticles));
}

void testDeterminism() {
  const tf::World world = makeWorld();
  const tf::TileRenderer renderer;
  tf::ViewOptions view;
  view.time = 0.75f;
  view.postFx = true;
  view.particles = true;

  const tf::Framebuffer first = renderer.render(world, view);
  const tf::Framebuffer second = renderer.render(world, view);
  const tf::Framebuffer isoFirst = renderer.renderIso(world, view);
  const tf::Framebuffer isoSecond = renderer.renderIso(world, view);

  CHECK(first.pixels() == second.pixels());
  CHECK(isoFirst.pixels() == isoSecond.pixels());
}

}  // namespace

int main() {
  testShadingAndPostFx();
  testDayPhases();
  testIsoMode();
  testParticles();
  testDeterminism();

  if (failures != 0) {
    std::cerr << failures << " visual integration check(s) failed\n";
    return 1;
  }
  std::cout << "All visual integration checks passed\n";
  return 0;
}
