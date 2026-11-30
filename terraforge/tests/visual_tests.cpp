#include <cmath>
#include <cstdint>
#include <iostream>

#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/IsoProjector.hpp"
#include "terraforge/render/Lighting.hpp"
#include "terraforge/render/Particles.hpp"
#include "terraforge/render/PostFX.hpp"
#include "terraforge/render/WaterAnimation.hpp"

static int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (condition) {                                                           \
      std::cout << "PASS: " #condition "\n";                                   \
    } else {                                                                   \
      std::cerr << "FAIL: " #condition " (line " << __LINE__ << ")\n";         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

namespace {

unsigned channelSum(tf::u32 color) {
  return ((color >> 16) & 0xFFu) + ((color >> 8) & 0xFFu) + (color & 0xFFu);
}

bool opaque(tf::u32 color) { return (color & 0xFF000000u) == 0xFF000000u; }

void setAllElevation(tf::World& world, tf::f32 elevation) {
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      tf::Tile* tile = world.tileAt(x, y);
      if (tile != nullptr) tile->elevation = elevation;
    }
  }
}

void testLighting() {
  tf::World world(64, 64);
  world.generate(1337u);  // synthetic world from a known seed

  tf::SunState sun;
  bool finite = true;
  bool inRange = true;
  for (int y = 0; y < world.height(); y += 3) {
    for (int x = 0; x < world.width(); x += 3) {
      const tf::f32 shade = tf::Lighting::hillshade(world, x, y, sun);
      finite = finite && std::isfinite(shade);
      inRange = inRange && shade >= 0.35f && shade <= 1.25f;
    }
  }
  CHECK(finite);
  CHECK(inRange);

  // A slope descending toward +x faces the sun (azimuth 0.7, altitude 0.6).
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      world.tileAt(x, y)->elevation = 0.85f - 0.012f * static_cast<tf::f32>(x);
    }
  }
  const tf::f32 facing = tf::Lighting::hillshade(world, 30, 30, sun);

  // Mirror the slope so it faces away from the sun.
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      world.tileAt(x, y)->elevation = 0.10f + 0.012f * static_cast<tf::f32>(x);
    }
  }
  const tf::f32 away = tf::Lighting::hillshade(world, 30, 30, sun);
  CHECK(facing > away);

  world.generate(1337u);
  bool aoRange = true;
  for (int y = 0; y < world.height(); y += 3) {
    for (int x = 0; x < world.width(); x += 3) {
      const tf::f32 ao = tf::Lighting::ambientOcclusion(world, x, y);
      aoRange = aoRange && std::isfinite(ao) && ao >= 0.6f && ao <= 1.f;
    }
  }
  CHECK(aoRange);

  setAllElevation(world, 0.5f);
  const tf::f32 flatAO = tf::Lighting::ambientOcclusion(world, 30, 30);
  world.tileAt(30, 30)->elevation = 0.1f;
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      if (dx == 0 && dy == 0) continue;
      world.tileAt(30 + dx, 30 + dy)->elevation = 0.9f;
    }
  }
  const tf::f32 valleyAO = tf::Lighting::ambientOcclusion(world, 30, 30);
  CHECK(valleyAO < flatAO);

  const tf::SunState noon{0.25f, 0.7f, 0.9f};
  const tf::SunState night{0.75f, 0.7f, -0.6f};
  const tf::u32 baseColor = 0xFF8FA0B0u;
  CHECK(channelSum(tf::Lighting::timeOfDayTint(baseColor, night)) <
        channelSum(tf::Lighting::timeOfDayTint(baseColor, noon)));
  CHECK(opaque(tf::Lighting::timeOfDayTint(baseColor, night)));
}

void testWaterAnimation() {
  const tf::u32 base = 0xFF2E70A8u;
  const tf::u32 still = tf::WaterAnimation::riverColor(base, 0.9f, 0.f);
  const tf::u32 later = tf::WaterAnimation::riverColor(base, 0.9f, 0.7f);
  const tf::u32 slow = tf::WaterAnimation::riverColor(base, 0.1f, 0.f);
  CHECK(still != later);
  CHECK(still != slow);
  CHECK(opaque(still) && opaque(later) && opaque(slow));

  const tf::u32 nearShore = tf::WaterAnimation::coastalFoam(base, 0.2f, 1.f);
  const tf::u32 farShore = tf::WaterAnimation::coastalFoam(base, 5.f, 1.f);
  CHECK(channelSum(nearShore) > channelSum(farShore));
  CHECK(farShore == base);
  CHECK(opaque(nearShore));
  CHECK(tf::WaterAnimation::coastalFoam(base, 0.2f, 0.f) !=
        tf::WaterAnimation::coastalFoam(base, 0.2f, 1.f));
}

void testParticles() {
  tf::ParticleSystem particles;
  particles.spawn(2, 10.f, 10.f, 1.f, 1.f, 0.05f, 7u);
  CHECK(particles.size() == 1u);
  particles.update(0.1f);
  CHECK(particles.size() == 0u);

  tf::ParticleSystem first;
  tf::ParticleSystem second;
  first.spawn(0, 5.f, 6.f, 1.f, 2.f, 10.f, 42u);
  second.spawn(0, 5.f, 6.f, 1.f, 2.f, 10.f, 42u);
  first.update(0.25f);
  second.update(0.25f);
  CHECK(first.size() == 1u && second.size() == 1u);
  CHECK(first.all()[0].x == second.all()[0].x);
  CHECK(first.all()[0].y == second.all()[0].y);
  CHECK(first.all()[0].vx == second.all()[0].vx);

  tf::ParticleSystem capped;
  for (int i = 0; i < 5000; ++i) {
    capped.spawn(static_cast<tf::u8>(i % 5), static_cast<tf::f32>(i),
                 0.f, 1.f, 1.f, 10.f, static_cast<unsigned>(i));
  }
  CHECK(capped.size() == 4096u);
  capped.clear();
  CHECK(capped.size() == 0u);
  CHECK(capped.all().empty());
}

void testPostFX() {
  const tf::SunState noon{0.25f, 0.7f, 0.9f};
  const tf::SunState night{0.75f, 0.7f, -0.6f};
  const tf::u32 sample = 0xFF8FA0B0u;
  const tf::u32 gradedNoon = tf::PostFX::grade(sample, noon);
  const tf::u32 gradedNight = tf::PostFX::grade(sample, night);
  CHECK(opaque(gradedNoon) && opaque(gradedNight));
  CHECK(channelSum(gradedNight) < channelSum(gradedNoon));
  CHECK((tf::PostFX::grade(0x80405060u, noon) & 0xFF000000u) == 0x80000000u);

  tf::Framebuffer vignetteBuffer(32, 32);
  vignetteBuffer.clear(0xFF909090u);
  tf::PostFX::vignette(vignetteBuffer, 0.35f);
  const tf::u32 corner = vignetteBuffer.pixels()[0];
  const tf::u32 center = vignetteBuffer.pixels()[16u * 32u + 16u];
  CHECK(channelSum(corner) < channelSum(center));
  CHECK(opaque(corner) && opaque(center));
  CHECK(vignetteBuffer.width() == 32 && vignetteBuffer.height() == 32);

  tf::Framebuffer bloomBuffer(16, 16);
  bloomBuffer.clear(0xFF101010u);
  bloomBuffer.set(8, 8, 0xFFFFFFFFu);
  const tf::u32 before = bloomBuffer.pixels()[8u * 16u + 9u];
  tf::PostFX::bloom(bloomBuffer, 190u, 0.5f);
  const tf::u32 after = bloomBuffer.pixels()[8u * 16u + 9u];
  CHECK(channelSum(after) > channelSum(before));
  bool allValid = true;
  for (tf::u32 pixel : bloomBuffer.pixels()) allValid = allValid && opaque(pixel);
  CHECK(allValid);
}

void testIsoProjector() {
  const tf::IsoProjector iso(100, 50);
  const tf::Vec2i origin = iso.project(0, 0, 0.f);
  const tf::Vec2i right = iso.project(1, 0, 0.f);
  const tf::Vec2i down = iso.project(0, 1, 0.f);
  const tf::Vec2i elevated = iso.project(0, 0, 1.f);

  CHECK(origin.x == 100 && origin.y == 50);
  CHECK(elevated.y < origin.y);
  CHECK(elevated.x == origin.x);
  CHECK(right.x != origin.x || right.y != origin.y);
  CHECK(down.x != origin.x || down.y != origin.y);
  CHECK(right.x != down.x || right.y != down.y);
  CHECK(right.x == 104 && right.y == 52);
  CHECK(down.x == 96 && down.y == 52);
}

}  // namespace

int main() {
  testLighting();
  testWaterAnimation();
  testParticles();
  testPostFX();
  testIsoProjector();

  if (failures != 0) {
    std::cerr << failures << " visual check(s) failed\n";
    return 1;
  }
  std::cout << "All visual checks passed\n";
  return 0;
}
