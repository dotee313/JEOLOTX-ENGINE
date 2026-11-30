#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/render/BorderRenderer.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/sim/Army.hpp"
#include "terraforge/sim/WarSim.hpp"

using tf::f32;
using tf::u32;
using tf::u8;

static int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (condition) {                                                           \
      std::cout << "PASS: " #condition "\n";                                    \
    } else {                                                                    \
      std::cerr << "FAIL: " #condition " (line " << __LINE__ << ")\n";          \
      ++failures;                                                               \
    }                                                                          \
  } while (false)

namespace {

constexpr int kWorld = 64;

int tileIndex(int x, int y) { return x + y * kWorld; }

void setBiome(tf::World& w, int x, int y, tf::Biome biome) {
  tf::Tile* tile = w.tileAt(x, y);
  if (tile == nullptr) {
    return;
  }
  tile->weights.fill(0.f);
  tile->weights[static_cast<std::size_t>(biome)] = 1.f;
  tile->terrain = static_cast<u8>(biome);
}

tf::Army& mutableArmy(tf::WarSim& sim, std::uint64_t id) {
  for (tf::Army& army : sim.armies()) {
    if (army.id == id) {
      return army;
    }
  }
  return sim.armies().front();
}

void setWholeWorld(tf::World& w, tf::Biome biome) {
  for (int y = 0; y < w.height(); ++y) {
    for (int x = 0; x < w.width(); ++x) {
      setBiome(w, x, y, biome);
    }
  }
}

void testRadiateDecayContestedFrontier() {
  tf::World w(kWorld, kWorld);
  tf::ControlField field(w, 3);
  CHECK(field.kingdomCount() == 3);
  CHECK(field.width() == kWorld && field.height() == kWorld);

  field.radiate(0, 10.f, 10.f, 1.f, 4.f);
  const f32 centre = field.get(0, tileIndex(10, 10));
  const f32 adjacent = field.get(0, tileIndex(11, 10));
  const f32 distant = field.get(0, tileIndex(24, 10));
  CHECK(centre > adjacent);
  CHECK(adjacent > distant);
  CHECK(distant >= 0.f);

  field.decay(1.f, 0.1f);
  CHECK(field.get(0, tileIndex(10, 10)) < centre);

  field.set(99, tileIndex(10, 10), 1.f);
  field.set(0, -1, 1.f);
  CHECK(field.get(99, tileIndex(10, 10)) == 0.f);
  CHECK(field.get(0, -1) == 0.f);

  field.radiate(1, 10.f, 10.f, 1.f, 4.f);
  const std::vector<int> contested = field.contested(0.2f);
  CHECK(std::find(contested.begin(), contested.end(), tileIndex(10, 10)) !=
        contested.end());

  const tf::ControlField empty(w, 3);
  CHECK(empty.frontier(0.3f).size() ==
        static_cast<std::size_t>(kWorld * kWorld));
}

void testDominant() {
  tf::World w(kWorld, kWorld);
  tf::ControlField field(w, 2);
  f32 strength = -1.f;
  CHECK(field.dominant(tileIndex(4, 4), &strength) == -1);
  CHECK(strength == 0.f);

  field.set(0, tileIndex(4, 4), 0.6f);
  field.set(1, tileIndex(4, 4), 0.3f);
  CHECK(field.dominant(tileIndex(4, 4), &strength) == 0);
  CHECK(std::abs(strength - 0.6f) < 1e-5f);

  field.set(0, tileIndex(4, 4), 0.01f);
  field.set(1, tileIndex(4, 4), 0.04f);
  CHECK(field.dominant(tileIndex(4, 4)) == -1);
  field.set(1, tileIndex(4, 4), 0.5f);
  CHECK(field.dominant(tileIndex(4, 4)) == 1);
}

void testCulturalCreep() {
  tf::World w(kWorld, kWorld);
  tf::ControlField field(w, 1);
  field.set(0, tileIndex(20, 20), 0.9f);
  const f32 before = field.get(0, tileIndex(21, 20));
  for (int i = 0; i < 40; ++i) {
    field.culturalCreep(0, 0.5f, 0.2f);
  }
  CHECK(field.get(0, tileIndex(21, 20)) > before + 0.01f);
  CHECK(field.get(0, tileIndex(20, 20)) == 0.9f);
}

void testMovementAndTerrain() {
  tf::World w(kWorld, kWorld);
  setWholeWorld(w, tf::Biome::Grass);
  setBiome(w, 10, 10, tf::Biome::Mountain);
  setBiome(w, 0, 0, tf::Biome::Ocean);

  tf::ControlField field(w, 2);
  tf::WarSim sim(5u);
  tf::Army& spawned = sim.spawn(0, tf::UnitKind::Infantry, 4.f, 5.f);
  const std::uint64_t id = spawned.id;
  const tf::Army* found = sim.get(id);
  CHECK(found != nullptr && found->owner == 0);
  CHECK(sim.get(999999) == nullptr);
  CHECK(sim.moveTo(id, tf::Vec2i{30, 5}, w));

  const f32 before = std::hypot(spawned.x - 30.5f, spawned.y - 5.5f);
  for (int i = 0; i < 20; ++i) {
    sim.tick(0.1f, w, field);
  }
  const tf::Army* moved = sim.get(id);
  const f32 after = std::hypot(moved->x - 30.5f, moved->y - 5.5f);
  CHECK(after < before);
  CHECK(moved->alive);

  CHECK(sim.terrainModifier(w, tf::Vec2i{10, 10}, tf::UnitKind::Infantry) >
        sim.terrainModifier(w, tf::Vec2i{10, 10}, tf::UnitKind::Cavalry));
  CHECK(sim.terrainModifier(w, tf::Vec2i{20, 20}, tf::UnitKind::Cavalry) >
        sim.terrainModifier(w, tf::Vec2i{20, 20}, tf::UnitKind::Infantry));
  CHECK(sim.terrainModifier(w, tf::Vec2i{0, 0}, tf::UnitKind::Infantry) <
        sim.terrainModifier(w, tf::Vec2i{20, 20}, tf::UnitKind::Infantry));
  CHECK(sim.terrainModifier(w, tf::Vec2i{0, 0}, tf::UnitKind::Ship) >
        sim.terrainModifier(w, tf::Vec2i{0, 0}, tf::UnitKind::Infantry));
}

struct CombatState {
  f32 winnerHp = 0.f;
  f32 loserHp = 0.f;
  bool winnerAlive = false;
  bool loserAlive = false;
};

CombatState runCombat(unsigned seed, f32 loserHp) {
  tf::World w(kWorld, kWorld);
  setWholeWorld(w, tf::Biome::Grass);
  tf::WarSim sim(seed);
  const std::uint64_t strongId =
      sim.spawn(0, tf::UnitKind::Infantry, 20.f, 20.f).id;
  const std::uint64_t weakId =
      sim.spawn(1, tf::UnitKind::Infantry, 20.4f, 20.f).id;
  tf::Army& strong = mutableArmy(sim, strongId);
  tf::Army& weak = mutableArmy(sim, weakId);
  strong.attack = weak.attack = 4.f;
  strong.morale = 1.f;
  strong.supply = 1.f;
  weak.morale = 0.1f;
  weak.supply = 0.1f;
  weak.hp = loserHp;
  sim.resolveCombat(strongId, weakId, w);
  return CombatState{strong.hp, weak.hp, strong.alive, weak.alive};
}

void testCombat() {
  const CombatState first = runCombat(11u, 35.f);
  const CombatState repeat = runCombat(11u, 35.f);
  CHECK(first.winnerAlive);
  CHECK(first.winnerHp < 35.f && first.winnerHp > 0.f);
  CHECK(first.loserHp < 35.f);
  CHECK(first.loserHp < first.winnerHp);
  CHECK(first.winnerHp == repeat.winnerHp);
  CHECK(first.loserHp == repeat.loserHp);
  CHECK(first.winnerAlive == repeat.winnerAlive);
  CHECK(first.loserAlive == repeat.loserAlive);

  const CombatState lethal = runCombat(12u, 5.f);
  CHECK(!lethal.loserAlive);
  CHECK(lethal.loserHp == 0.f);
  CHECK(lethal.winnerAlive);

  // The winner of a tick's combat projects control onto the contested tile.
  tf::World w(kWorld, kWorld);
  setWholeWorld(w, tf::Biome::Grass);
  tf::ControlField field(w, 2);
  tf::WarSim sim(13u);
  const std::uint64_t winnerId =
      sim.spawn(0, tf::UnitKind::Infantry, 20.f, 20.f).id;
  const std::uint64_t loserId =
      sim.spawn(1, tf::UnitKind::Infantry, 20.1f, 20.f).id;
  mutableArmy(sim, winnerId).morale = 1.f;
  mutableArmy(sim, winnerId).supply = 1.f;
  mutableArmy(sim, loserId).morale = 0.1f;
  mutableArmy(sim, loserId).supply = 0.1f;
  mutableArmy(sim, loserId).hp = 5.f;
  sim.tick(0.1f, w, field);
  CHECK(!sim.get(loserId)->alive);
  CHECK(sim.get(loserId) != nullptr && !sim.get(loserId)->alive);
  CHECK(field.get(0, tileIndex(20, 20)) > 0.f);
}

void testBorderRenderer() {
  tf::World w(kWorld, kWorld);
  tf::ControlField field(w, 2);
  const std::vector<u32> colors = {0xFFD04040u, 0xFF4060D0u};

  field.set(0, tileIndex(5, 5), 0.8f);
  field.set(1, tileIndex(5, 5), 0.7f);  // contested
  field.set(0, tileIndex(6, 5), 0.8f);  // owned, not contested
  // tileIndex(7, 5) remains neutral.

  tf::Framebuffer fb(kWorld, kWorld);
  tf::BorderRenderer::draw(fb, field, colors, 0.f, 1.f);
  const u32 contestedPixel = fb.pixels()[static_cast<std::size_t>(tileIndex(5, 5))];
  const u32 ownedPixel = fb.pixels()[static_cast<std::size_t>(tileIndex(6, 5))];
  const u32 neutralPixel = fb.pixels()[static_cast<std::size_t>(tileIndex(7, 5))];
  CHECK(contestedPixel != neutralPixel);
  CHECK(contestedPixel != ownedPixel);

  tf::Framebuffer later(kWorld, kWorld);
  tf::BorderRenderer::draw(later, field, colors, 1.f, 1.f);
  CHECK(later.pixels()[static_cast<std::size_t>(tileIndex(5, 5))] !=
        contestedPixel);

  tf::Framebuffer small(3, 2);
  tf::BorderRenderer::draw(small, field, colors, 0.f, 2.f);
  CHECK(small.pixels().size() == 6u);

  tf::Framebuffer oversized(kWorld + 6, kWorld + 6);
  tf::BorderRenderer::draw(oversized, field, colors, 0.f, 0.5f);
  CHECK(oversized.pixels().size() ==
        static_cast<std::size_t>((kWorld + 6) * (kWorld + 6)));

  tf::Framebuffer zoomed(8, 8);
  tf::BorderRenderer::draw(zoomed, field, colors, 0.f, 0.f);
  CHECK(zoomed.pixels().size() == 64u);
}

bool sameArmy(const tf::Army& a, const tf::Army& b) {
  return a.id == b.id && a.owner == b.owner && a.kind == b.kind &&
         a.x == b.x && a.y == b.y && a.hp == b.hp && a.morale == b.morale &&
         a.supply == b.supply && a.attack == b.attack && a.speed == b.speed &&
         a.goal.x == b.goal.x && a.goal.y == b.goal.y && a.alive == b.alive;
}

bool sameArmies(const tf::WarSim& a, const tf::WarSim& b) {
  const auto& left = a.armies();
  const auto& right = b.armies();
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (!sameArmy(left[i], right[i])) {
      return false;
    }
  }
  return true;
}

void testDeterminism() {
  tf::World w(kWorld, kWorld);
  setWholeWorld(w, tf::Biome::Grass);

  const auto run = [&w](unsigned seed) {
    tf::ControlField field(w, 2);
    tf::WarSim sim(seed);
    const std::uint64_t aId = sim.spawn(0, tf::UnitKind::Infantry, 5.f, 5.f).id;
    const std::uint64_t bId = sim.spawn(1, tf::UnitKind::Archer, 5.4f, 5.f).id;
    const std::uint64_t cId = sim.spawn(0, tf::UnitKind::Cavalry, 40.f, 40.f).id;
    mutableArmy(sim, aId).goal = tf::Vec2i{28, 12};
    mutableArmy(sim, bId).goal = tf::Vec2i{-1, -1};
    mutableArmy(sim, cId).goal = tf::Vec2i{10, 40};
    for (int i = 0; i < 200; ++i) {
      sim.tick(0.05f, w, field);
    }
    return sim;
  };

  tf::WarSim first = run(777u);
  tf::WarSim second = run(777u);
  CHECK(first.seed() == 777u);
  CHECK(sameArmies(first, second));
  CHECK(first.armies().size() == 3u);
}

}  // namespace

int main() {
  testRadiateDecayContestedFrontier();
  testDominant();
  testCulturalCreep();
  testMovementAndTerrain();
  testCombat();
  testBorderRenderer();
  testDeterminism();

  if (failures == 0) {
    std::cout << "ALL BORDER TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " BORDER TEST(S) FAILED\n";
  return 1;
}
