#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <set>
#include <vector>

#include "terraforge/core/World.hpp"
#include "terraforge/terrain/Tectonics.hpp"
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

std::uint64_t hashTerrain(const tf::World& world) {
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
      mix(std::bit_cast<std::uint32_t>(tile->flow));
      mix(static_cast<std::uint64_t>(tile->river));
      mix(static_cast<std::uint64_t>(tile->plate));
    }
  }
  return hash;
}

void testDeterminism() {
  tf::TerrainGenerator generator;
  const tf::TerrainOptions options;

  tf::World first(128, 128);
  tf::World second(128, 128);
  generator.generate(first, 4242u, options);
  const std::uint64_t hashA = hashTerrain(first);
  generator.generate(second, 4242u, options);
  const std::uint64_t hashB = hashTerrain(second);
  generator.generate(second, 4243u, options);
  const std::uint64_t hashC = hashTerrain(second);

  std::cout << "Hashes: seed 4242 = " << hashA << ", seed 4243 = " << hashC
            << "\n";
  CHECK(hashA == hashB);
  CHECK(hashC != hashA);
}

void testErosionChangesTerrain() {
  tf::TerrainGenerator generator;
  tf::TerrainOptions withoutErosion;
  withoutErosion.domainWarp = false;
  withoutErosion.tectonics = false;
  withoutErosion.rivers = false;
  withoutErosion.erosion = false;
  tf::TerrainOptions withErosion = withoutErosion;
  withErosion.erosion = true;

  tf::World before(128, 128);
  tf::World after(128, 128);
  generator.generate(before, 777u, withoutErosion);
  generator.generate(after, 777u, withErosion);

  int differing = 0;
  double meanBefore = 0.0;
  double meanAfter = 0.0;
  double movedSediment = 0.0;
  for (int y = 0; y < before.height(); ++y) {
    for (int x = 0; x < before.width(); ++x) {
      const float a = before.tileAt(x, y)->elevation;
      const float b = after.tileAt(x, y)->elevation;
      meanBefore += a;
      meanAfter += b;
      movedSediment += std::abs(static_cast<double>(b) - a);
      if (a != b) {
        ++differing;
      }
    }
  }
  const int total = before.width() * before.height();
  meanBefore /= total;
  meanAfter /= total;

  std::cout << "Erosion: " << differing << " tiles changed, mean "
            << meanBefore << " -> " << meanAfter << ", moved sediment "
            << movedSediment << "\n";
  CHECK(differing > 0);
  CHECK(movedSediment > 0.0);
  CHECK(meanAfter < meanBefore || movedSediment > 1.0);
}

void testRiversDrainDownhill() {
  tf::TerrainGenerator generator;
  const tf::TerrainOptions options;
  tf::World world(128, 128);
  generator.generate(world, 9001u, options);

  int riverTiles = 0;
  int lakeTiles = 0;
  int badFlow = 0;
  int badDrainage = 0;
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if ((tile->river & tf::terrain::hydrology::kRiverBit) == 0) {
        continue;
      }
      ++riverTiles;
      if (tile->flow + 1e-6f < options.riverThreshold) {
        ++badFlow;
      }
      bool hasLowerNeighbour = false;
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          if (dx == 0 && dy == 0) {
            continue;
          }
          const tf::Tile* neighbour = world.tileAt(x + dx, y + dy);
          if (neighbour != nullptr &&
              neighbour->elevation < tile->elevation - 1e-6f) {
            hasLowerNeighbour = true;
          }
        }
      }
      const bool isLake =
          (tile->river & tf::terrain::hydrology::kLakeBit) != 0;
      if (isLake) {
        ++lakeTiles;
      }
      if (!hasLowerNeighbour && !isLake) {
        ++badDrainage;
      }
    }
  }

  std::cout << "Rivers: " << riverTiles << " channel tiles, " << lakeTiles
            << " marked sinks\n";
  CHECK(riverTiles > 0);
  CHECK(badFlow == 0);
  CHECK(badDrainage == 0);
}

void testPlatesAndRidges() {
  constexpr unsigned seed = 5150u;
  tf::World world(128, 128);
  world.generate(seed);

  const tf::terrain::tectonics::PlateField field(world.width(),
                                                 world.height(), seed);
  const tf::terrain::tectonics::PlateField repeat(world.width(),
                                                  world.height(), seed);
  std::set<int> plateIds;
  float minRidge = 1.f;
  float maxRidge = 0.f;
  bool deterministic = true;

  for (int y = 0; y < world.height(); y += 2) {
    for (int x = 0; x < world.width(); x += 2) {
      const tf::terrain::tectonics::PlateSample sample =
          field.sample(static_cast<float>(x), static_cast<float>(y));
      plateIds.insert(sample.plate);
      minRidge = std::min(minRidge, sample.ridge);
      maxRidge = std::max(maxRidge, sample.ridge);
      if (sample.ridge != repeat.sample(static_cast<float>(x),
                                        static_cast<float>(y)).ridge) {
        deterministic = false;
      }
    }
  }

  std::cout << "Plates: " << plateIds.size() << " ids, ridge range "
            << minRidge << ".." << maxRidge << "\n";
  CHECK(plateIds.size() > 1);
  CHECK(maxRidge - minRidge > 0.05f);
  CHECK(deterministic);

  tf::World uplifted(128, 128);
  uplifted.generate(seed);
  tf::terrain::tectonics::apply(uplifted, seed);

  double boundarySum = 0.0;
  double interiorSum = 0.0;
  int boundaryCount = 0;
  int interiorCount = 0;
  for (int y = 0; y < uplifted.height(); ++y) {
    for (int x = 0; x < uplifted.width(); ++x) {
      const tf::terrain::tectonics::PlateSample sample =
          field.sample(static_cast<float>(x), static_cast<float>(y));
      const float elevation = uplifted.tileAt(x, y)->elevation;
      if (sample.boundary > 0.5f) {
        boundarySum += elevation;
        ++boundaryCount;
      } else if (sample.boundary < 0.01f) {
        interiorSum += elevation;
        ++interiorCount;
      }
    }
  }
  CHECK(boundaryCount > 0);
  CHECK(interiorCount > 0);
  CHECK(boundarySum / boundaryCount > interiorSum / interiorCount);
}

void testBiomeVariety() {
  constexpr int biomeCount = static_cast<int>(tf::Biome::COUNT);
  tf::World world(256, 256);
  tf::TerrainGenerator generator;
  generator.generate(world, 1337u);

  std::array<int, biomeCount> dominant{};
  int normalized = 0;
  const int total = world.width() * world.height();
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      float sum = 0.f;
      for (const float weight : tile->weights) {
        sum += weight;
      }
      if (std::abs(sum - 1.f) < 1e-3f) {
        ++normalized;
      }
      int bestBiome = 0;
      float bestWeight = -1.f;
      for (int biome = 0; biome < biomeCount; ++biome) {
        if (tile->weights[static_cast<std::size_t>(biome)] > bestWeight) {
          bestWeight = tile->weights[static_cast<std::size_t>(biome)];
          bestBiome = biome;
        }
      }
      ++dominant[static_cast<std::size_t>(bestBiome)];
    }
  }

  std::cout << "Biomes:";
  for (int biome = 0; biome < biomeCount; ++biome) {
    std::cout << " " << biome << "=" << dominant[static_cast<std::size_t>(biome)];
  }
  std::cout << "\n";
  CHECK(normalized == total);
  for (int biome = 0; biome < biomeCount; ++biome) {
    CHECK(dominant[static_cast<std::size_t>(biome)] > 0);
  }
}

void testM0Fallback() {
  tf::TerrainGenerator generator;
  tf::TerrainOptions options;
  options.domainWarp = false;
  options.erosion = false;
  options.rivers = false;
  options.tectonics = false;

  tf::World generated(128, 128);
  tf::World baseline(128, 128);
  generator.generate(generated, 1337u, options);
  baseline.generate(1337u);
  CHECK(hashTerrain(generated) == hashTerrain(baseline));
}

double testPerformance() {
  tf::World world(256, 256);
  tf::TerrainGenerator generator;
  const auto start = std::chrono::steady_clock::now();
  generator.generate(world, 1337u);
  const auto end = std::chrono::steady_clock::now();
  const double elapsed =
      std::chrono::duration<double, std::milli>(end - start).count();
  std::cout << "Performance: 256x256 full generation took " << elapsed
            << " ms\n";
  CHECK(elapsed < 5000.0);
  return elapsed;
}

}  // namespace

int main() {
  testDeterminism();
  testErosionChangesTerrain();
  testRiversDrainDownhill();
  testPlatesAndRidges();
  testBiomeVariety();
  testM0Fallback();
  testPerformance();

  if (failures == 0) {
    std::cout << "ALL TERRAIN TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " TERRAIN TEST(S) FAILED\n";
  return 1;
}
