#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>

#include "terraforge/core/Chunk.hpp"
#include "terraforge/core/Entity.hpp"
#include "terraforge/core/World.hpp"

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

std::uint64_t hashWorld(const tf::World& world) {
  std::uint64_t hash = 1469598103934665603ull;
  const auto mix = [&hash](std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
  };

  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        mix(0xDEADBEEFull);
        continue;
      }
      mix(std::bit_cast<std::uint32_t>(tile->elevation));
      mix(std::bit_cast<std::uint32_t>(tile->moisture));
      mix(std::bit_cast<std::uint32_t>(tile->temperature));
      mix(static_cast<std::uint64_t>(tile->terrain));
      mix(static_cast<std::uint64_t>(tile->resources));
      mix(static_cast<std::uint64_t>(tile->infrastructure));
      mix(static_cast<std::uint64_t>(tile->owner + 1));
      mix(std::bit_cast<std::uint32_t>(tile->control));
      mix(std::bit_cast<std::uint32_t>(tile->culturalInfluence));
      for (const float weight : tile->weights) {
        mix(std::bit_cast<std::uint32_t>(weight));
      }
    }
  }
  return hash;
}

void testWorldLayout() {
  tf::World world(512, 512);
  CHECK(world.width() == 512);
  CHECK(world.height() == 512);
  CHECK(world.chunkCols() == 8);
  CHECK(world.chunkRows() == 8);
  CHECK(world.chunkCount() == 64);

  CHECK(world.chunkAt(0, 0) != nullptr);
  CHECK(world.chunkAt(7, 7) != nullptr);
  CHECK(world.chunkAt(-1, 0) == nullptr);
  CHECK(world.chunkAt(8, 0) == nullptr);
  CHECK(world.chunkAt(0, 8) == nullptr);
}

void testTileAtAndRoundTrip() {
  tf::World world(512, 512);

  tf::Tile* tile = world.tileAt(10, 20);
  CHECK(tile != nullptr);
  if (tile != nullptr) {
    tile->terrain = 7;
    tile->control = 0.25f;
  }
  CHECK(world.tileAt(10, 20) != nullptr);
  CHECK(world.tileAt(10, 20)->terrain == 7);
  CHECK(std::abs(world.tileAt(10, 20)->control - 0.25f) < 1e-6f);

  const tf::Chunk* chunk = world.chunkAt(0, 0);
  CHECK(chunk != nullptr);
  if (chunk != nullptr) {
    CHECK(&chunk->at(10, 20) == world.tileAt(10, 20));
  }

  CHECK(world.tileAt(-1, 0) == nullptr);
  CHECK(world.tileAt(0, -1) == nullptr);
  CHECK(world.tileAt(512, 0) == nullptr);
  CHECK(world.tileAt(0, 512) == nullptr);
}

void testGenerationDeterminism() {
  tf::World world(512, 512);

  world.generate(1234u);
  const std::uint64_t first = hashWorld(world);
  CHECK(world.seed() == 1234u);

  world.generate(1234u);
  const std::uint64_t second = hashWorld(world);
  CHECK(first == second);

  world.generate(5678u);
  const std::uint64_t third = hashWorld(world);
  CHECK(third != first);
  CHECK(world.seed() == 5678u);
}

void testBiomeWeights() {
  tf::World world(512, 512);
  world.generate(4321u);

  int normalized = 0;
  int mixed = 0;
  const int total = world.width() * world.height();

  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        continue;
      }

      float sum = 0.f;
      int strong = 0;
      for (const float weight : tile->weights) {
        sum += weight;
        if (weight > 0.02f) {
          ++strong;
        }
      }
      if (std::abs(sum - 1.f) < 1e-3f) {
        ++normalized;
      }
      if (strong >= 3) {
        ++mixed;
      }
    }
  }

  CHECK(normalized == total);
  CHECK(mixed > total / 2);
}

void testBiomeVariety() {
  constexpr int count = static_cast<int>(tf::Biome::COUNT);
  tf::World world(256, 256);
  world.generate(1337u);

  std::array<int, count> dominant{};
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if (tile != nullptr && tile->terrain < count) {
        ++dominant[tile->terrain];
      }
    }
  }

  for (int biome = 0; biome < count; ++biome) {
    CHECK(dominant[biome] > 0);
  }
}

void testEntities() {
  tf::EntityRegistry registry;

  tf::Entity& settlement = registry.spawn(tf::EntityType::Settlement, 1.f, 2.f, 3);
  CHECK(settlement.id == 1);
  CHECK(settlement.type == tf::EntityType::Settlement);
  CHECK(settlement.owner == 3);

  tf::Entity& army = registry.spawn(tf::EntityType::Army, 4.f, 5.f, 6, 75.f);
  CHECK(army.id == 2);
  CHECK(army.type == tf::EntityType::Army);
  CHECK(registry.size() == 2);

  CHECK(registry.get(1) != nullptr);
  CHECK(registry.get(1)->type == tf::EntityType::Settlement);
  CHECK(registry.get(999) == nullptr);

  CHECK(registry.remove(1));
  CHECK(!registry.remove(1));
  CHECK(registry.get(1) == nullptr);
  CHECK(registry.size() == 1);
  CHECK(registry.all()[0].id == 2);
}

void testChunkClamping() {
  tf::Chunk chunk;
  chunk.coord = tf::Vec2i{2, 3};
  CHECK(chunk.coord.x == 2);
  CHECK(chunk.coord.y == 3);
  CHECK(chunk.dirty);

  chunk.at(0, 0).resources = 42u;
  chunk.at(63, 63).resources = 99u;
  CHECK(&chunk.at(-5, -5) == &chunk.at(0, 0));
  CHECK(&chunk.at(9999, 9999) == &chunk.at(63, 63));
  CHECK(chunk.at(-5, -5).resources == 42u);
  CHECK(chunk.at(9999, 9999).resources == 99u);
  CHECK(&chunk.at(63, 63) != &chunk.at(0, 0));
}

}  // namespace

int main() {
  testWorldLayout();
  testTileAtAndRoundTrip();
  testGenerationDeterminism();
  testBiomeWeights();
  testBiomeVariety();
  testEntities();
  testChunkClamping();

  if (failures == 0) {
    std::cout << "ALL CORE TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " CORE TEST(S) FAILED\n";
  return 1;
}
