#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/sim/Economy.hpp"
#include "terraforge/sim/Rng.hpp"
#include "terraforge/sim/Settlement.hpp"
#include "terraforge/sim/SettlementSim.hpp"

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

constexpr int RES = static_cast<int>(tf::Resource::COUNT);

std::uint64_t hashFloat(float value) {
  return static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value));
}

std::uint64_t hashSim(tf::SettlementSim& sim) {
  std::uint64_t hash = 1469598103934665603ull;
  const auto mix = [&hash](std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
  };

  for (const tf::Settlement& s : sim.settlements()) {
    mix(s.id);
    mix(hashFloat(s.x));
    mix(hashFloat(s.y));
    mix(static_cast<std::uint64_t>(static_cast<std::int64_t>(s.owner)) + 1u);
    mix(hashFloat(s.pop));
    mix(hashFloat(s.food));
    mix(hashFloat(s.housing));
    mix(hashFloat(s.sanitation));
    mix(hashFloat(s.defense));
    mix(hashFloat(s.wealth));
    for (const float value : s.stock) {
      mix(hashFloat(value));
    }
    mix(hashFloat(s.satisfaction));
    mix(s.alive ? 1u : 0u);
  }
  for (const tf::TradeRoute& r : sim.routes()) {
    mix(r.id);
    mix(r.a);
    mix(r.b);
    mix(hashFloat(r.wealth));
    mix(hashFloat(r.distance));
    mix(r.blocked ? 1u : 0u);
  }
  return hash;
}

void makeGrass(tf::World& w, int cx, int cy) {
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      tf::Tile* tile = w.tileAt(cx + dx, cy + dy);
      if (tile != nullptr) {
        tile->weights.fill(0.f);
        tile->weights[static_cast<std::size_t>(tf::Biome::Grass)] = 1.f;
        tile->river = 0;
      }
    }
  }
}

void testRng() {
  tf::Rng a(42);
  tf::Rng b(42);
  tf::Rng c(43);
  bool same = true;
  for (int i = 0; i < 16; ++i) {
    if (a.next() != b.next()) {
      same = false;
    }
  }
  CHECK(same);
  CHECK(tf::Rng(42).next() != tf::Rng(43).next());

  tf::Rng unitRng(7);
  bool unitOk = true;
  bool rangeOk = true;
  for (int i = 0; i < 1000; ++i) {
    const float value = unitRng.unit();
    if (!(value >= 0.f && value < 1.f)) {
      unitOk = false;
    }
    const int sampled = unitRng.range(5, 15);
    if (!(sampled >= 5 && sampled < 15)) {
      rangeOk = false;
    }
  }
  CHECK(unitOk);
  CHECK(rangeOk);
  CHECK(unitRng.range(3, 3) == 3);
}

void testSpawnAndRegistry() {
  tf::World w(64, 64);
  makeGrass(w, 10, 10);

  tf::SettlementSim sim(11u);
  const std::uint64_t outsideId = sim.spawn(w, -50.f, -20.f, 1, 50.f).id;
  tf::Settlement& outside = sim.settlements()[0];
  CHECK(outside.x == 0.f);
  CHECK(outside.y == 0.f);
  CHECK(outside.housing > 59.9f && outside.housing < 60.1f);
  CHECK(outside.food > 39.9f && outside.food < 40.1f);

  const std::uint64_t farId = sim.spawn(w, 9999.f, 9999.f, 2, 50.f).id;
  tf::Settlement& far = sim.settlements()[1];
  CHECK(far.x == 63.f);
  CHECK(far.y == 63.f);
  CHECK(farId != outsideId);

  const std::uint64_t localId = sim.spawn(w, 10.4f, 10.6f, 7, 50.f).id;
  tf::Settlement& local = sim.settlements()[2];
  CHECK(localId != outsideId && localId != farId);
  CHECK(local.owner == 7);
  CHECK(local.stock[static_cast<std::size_t>(tf::Resource::Food)] > 0.f);

  const tf::Settlement* found = sim.get(localId);
  CHECK(found != nullptr);
  CHECK(found != nullptr && found->owner == 7);
  CHECK(sim.get(999999) == nullptr);
  CHECK(sim.settlements().size() == 3);

  CHECK(!sim.remove(999999));
  CHECK(sim.remove(localId));
  CHECK(sim.get(localId) == nullptr);
  CHECK(sim.settlements().size() == 2);

  sim.link(outsideId, farId);
  CHECK(sim.remove(farId));
  CHECK(sim.routes().empty());
}

void testProduction() {
  tf::World w(64, 64);
  tf::Tile* forest = w.tileAt(20, 20);
  tf::Tile* ocean = w.tileAt(40, 20);
  forest->weights.fill(0.f);
  forest->weights[static_cast<std::size_t>(tf::Biome::Forest)] = 1.f;
  ocean->weights.fill(0.f);
  ocean->weights[static_cast<std::size_t>(tf::Biome::Ocean)] = 1.f;

  tf::Settlement s;
  s.x = 20.f;
  s.y = 20.f;
  const auto forestProd = tf::Economy::production(w, s);
  s.x = 40.f;
  const auto oceanProd = tf::Economy::production(w, s);
  CHECK(forestProd[static_cast<std::size_t>(tf::Resource::Wood)] >
        oceanProd[static_cast<std::size_t>(tf::Resource::Wood)]);

  tf::World riverWorld(64, 64);
  tf::Tile* withRiver = riverWorld.tileAt(10, 10);
  tf::Tile* withoutRiver = riverWorld.tileAt(30, 10);
  withRiver->weights.fill(0.f);
  withRiver->weights[static_cast<std::size_t>(tf::Biome::Grass)] = 1.f;
  withRiver->river = 1;
  withoutRiver->weights.fill(0.f);
  withoutRiver->weights[static_cast<std::size_t>(tf::Biome::Grass)] = 1.f;
  withoutRiver->river = 0;

  s.x = 10.f;
  s.y = 10.f;
  const auto riverProd = tf::Economy::production(riverWorld, s);
  s.x = 30.f;
  const auto dryProd = tf::Economy::production(riverWorld, s);
  CHECK(riverProd[static_cast<std::size_t>(tf::Resource::Food)] >
        dryProd[static_cast<std::size_t>(tf::Resource::Food)]);

  s.x = 20.f;
  s.pop = 100.f;
  CHECK(tf::Economy::taxRevenue(s, 0.1f) > 0.f);
}

void runDays(tf::SettlementSim& sim, tf::World& w, int ticks, float taxRate) {
  for (int i = 0; i < ticks; ++i) {
    sim.tick(w, 0.05f, taxRate);
  }
}

void testPopulation() {
  tf::World fedWorld(64, 64);
  makeGrass(fedWorld, 10, 10);
  tf::SettlementSim fed(3u);
  tf::Settlement& thriving = fed.spawn(fedWorld, 10.5f, 10.5f, 0, 100.f);
  thriving.food = 5000.f;
  thriving.housing = 1000.f;
  thriving.sanitation = 0.9f;
  runDays(fed, fedWorld, 200, 0.05f);
  CHECK(thriving.pop > 100.f);

  tf::World emptyWorld(64, 64);
  tf::SettlementSim starving(3u);
  tf::Settlement& dying = starving.spawn(emptyWorld, 40.5f, 40.5f, 0, 100.f);
  dying.food = 0.f;
  dying.stock.fill(0.f);
  runDays(starving, emptyWorld, 200, 0.05f);
  CHECK(dying.pop < 100.f);
}

void testTax() {
  tf::World w(64, 64);
  makeGrass(w, 10, 10);

  tf::SettlementSim low(5u);
  tf::SettlementSim high(5u);
  tf::Settlement& a = low.spawn(w, 10.5f, 10.5f, 0, 100.f);
  tf::Settlement& b = high.spawn(w, 10.5f, 10.5f, 0, 100.f);
  for (tf::Settlement* s : {&a, &b}) {
    s->wealth = 50.f;
    s->food = 1000.f;
    s->housing = 300.f;
    s->sanitation = 0.7f;
  }
  runDays(low, w, 200, 0.05f);
  runDays(high, w, 200, 0.60f);
  CHECK(b.wealth < a.wealth);
  CHECK(b.satisfaction < a.satisfaction);
}

void testMigration() {
  tf::World w(64, 64);  // barren: no local food production
  tf::SettlementSim sim(9u);
  sim.spawn(w, 10.f, 10.f, 0, 100.f);
  sim.spawn(w, 18.f, 10.f, 0, 20.f);

  // Set fields after both spawns: spawn() may reallocate the vector.
  tf::Settlement& source = sim.settlements()[0];
  source.food = 0.f;
  source.stock.fill(0.f);
  source.sanitation = 0.1f;
  tf::Settlement& target = sim.settlements()[1];
  target.food = 10000.f;
  target.stock[static_cast<std::size_t>(tf::Resource::Food)] = 10000.f;
  target.wealth = 5000.f;
  target.housing = 1000.f;
  target.sanitation = 0.9f;

  runDays(sim, w, 200, 0.1f);
  CHECK(sim.settlements()[0].pop < 100.f);
  CHECK(sim.settlements()[1].pop > 30.f);
}

void testTrade() {
  tf::World w(64, 64);
  makeGrass(w, 10, 10);
  makeGrass(w, 30, 10);

  tf::SettlementSim linked(13u);
  linked.spawn(w, 10.5f, 10.5f, 0, 100.f);
  linked.spawn(w, 30.5f, 10.5f, 0, 100.f);
  for (tf::Settlement& s : linked.settlements()) {
    s.food = 1000.f;
    s.housing = 300.f;
  }
  tf::TradeRoute& route =
      linked.link(linked.settlements()[0].id, linked.settlements()[1].id);
  CHECK(std::abs(route.distance - 20.f) < 0.01f);
  runDays(linked, w, 200, 0.f);
  CHECK(linked.settlements()[0].wealth > 0.f);
  CHECK(linked.settlements()[1].wealth > 0.f);
  CHECK(route.wealth > 0.f);

  tf::SettlementSim unlinked(13u);
  unlinked.spawn(w, 10.5f, 10.5f, 0, 100.f);
  unlinked.spawn(w, 30.5f, 10.5f, 0, 100.f);
  for (tf::Settlement& s : unlinked.settlements()) {
    s.food = 1000.f;
    s.housing = 300.f;
  }
  runDays(unlinked, w, 200, 0.f);
  CHECK(linked.settlements()[0].wealth > unlinked.settlements()[0].wealth);

  tf::SettlementSim blocked(13u);
  blocked.spawn(w, 10.5f, 10.5f, 0, 100.f);
  blocked.spawn(w, 30.5f, 10.5f, 0, 100.f);
  for (tf::Settlement& s : blocked.settlements()) {
    s.food = 1000.f;
    s.housing = 300.f;
  }
  tf::TradeRoute& blockedRoute =
      blocked.link(blocked.settlements()[0].id, blocked.settlements()[1].id);
  blockedRoute.blocked = true;
  runDays(blocked, w, 200, 0.f);
  CHECK(blocked.settlements()[0].wealth == 0.f);
  CHECK(blocked.settlements()[1].wealth == 0.f);
  CHECK(blockedRoute.wealth == 0.f);
}

void testDeterminism() {
  tf::World w(64, 64);
  makeGrass(w, 10, 10);
  makeGrass(w, 30, 10);

  auto build = [&w](unsigned seed) {
    tf::SettlementSim sim(seed);
    sim.spawn(w, 10.5f, 10.5f, 1, 100.f);
    sim.spawn(w, 30.5f, 10.5f, 2, 80.f);
    tf::Settlement& a = sim.settlements()[0];
    tf::Settlement& b = sim.settlements()[1];
    a.food = 4000.f;
    a.housing = 500.f;
    b.food = 2000.f;
    b.housing = 400.f;
    b.wealth = 100.f;
    sim.link(a.id, b.id);
    runDays(sim, w, 200, 0.12f);
    return sim;
  };

  tf::SettlementSim first = build(777u);
  tf::SettlementSim second = build(777u);
  CHECK(hashSim(first) == hashSim(second));

  tf::SettlementSim different = build(778u);
  CHECK(hashSim(first) != hashSim(different));
  CHECK(first.settlements().size() == 2);
  CHECK(first.routes().size() == 1);
  CHECK(RES == 5);
}

}  // namespace

int main() {
  testRng();
  testSpawnAndRegistry();
  testProduction();
  testPopulation();
  testTax();
  testMigration();
  testTrade();
  testDeterminism();

  if (failures == 0) {
    std::cout << "ALL SIM TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " SIM TEST(S) FAILED\n";
  return 1;
}
