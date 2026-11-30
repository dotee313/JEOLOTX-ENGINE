// Milestone 6 save/load tests. Standalone: g++ -std=c++20 -O2 -I T/include
// T/tests/save_tests.cpp -o /tmp/tf_save_tests && /tmp/tf_save_tests

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "terraforge/core/World.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/pol/Diplomacy.hpp"
#include "terraforge/pol/Faction.hpp"
#include "terraforge/pol/PoliticsSim.hpp"
#include "terraforge/sim/Army.hpp"
#include "terraforge/sim/SaveGame.hpp"
#include "terraforge/sim/SettlementSim.hpp"
#include "terraforge/sim/WarSim.hpp"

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

const std::string kPath = "/tmp/terraforge_milestone6.tf";
const std::string kTmp = kPath + ".tmp";
const std::string kBadVersion = "/tmp/terraforge_milestone6_badversion.tf";
const std::string kTruncated = "/tmp/terraforge_milestone6_truncated.tf";
const std::string kFuture = "/tmp/terraforge_milestone6_future.tf";
const std::string kWrongSize = "/tmp/terraforge_milestone6_wrongsize.tf";

std::uint64_t mix(std::uint64_t hash, std::uint64_t value) {
  hash ^= value;
  hash *= 1099511628211ull;
  return hash;
}

std::uint64_t hashFloat(tf::f32 value) {
  return static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value));
}

std::uint64_t hashString(std::uint64_t hash, const std::string& text) {
  hash = mix(hash, text.size());
  for (const char ch : text) {
    hash = mix(hash, static_cast<unsigned char>(ch));
  }
  return hash;
}

std::uint64_t hashWorld(const tf::World& world) {
  std::uint64_t hash = 1469598103934665603ull;
  hash = mix(hash, world.seed());
  hash = mix(hash, static_cast<std::uint64_t>(world.width()));
  hash = mix(hash, static_cast<std::uint64_t>(world.height()));
  for (int y = 0; y < world.height(); ++y) {
    for (int x = 0; x < world.width(); ++x) {
      const tf::Tile* tile = world.tileAt(x, y);
      if (tile == nullptr) {
        hash = mix(hash, 0xDEADBEEFull);
        continue;
      }
      hash = mix(hash, hashFloat(tile->elevation));
      hash = mix(hash, hashFloat(tile->moisture));
      hash = mix(hash, hashFloat(tile->temperature));
      for (const tf::f32 weight : tile->weights) {
        hash = mix(hash, hashFloat(weight));
      }
      hash = mix(hash, tile->terrain);
      hash = mix(hash, tile->resources);
      hash = mix(hash, tile->infrastructure);
      hash = mix(hash, static_cast<std::uint64_t>(tile->owner));
      hash = mix(hash, hashFloat(tile->control));
      hash = mix(hash, hashFloat(tile->culturalInfluence));
      hash = mix(hash, hashFloat(tile->flow));
      hash = mix(hash, tile->river);
      hash = mix(hash, tile->plate);
    }
  }
  return hash;
}

std::uint64_t hashSettlements(const tf::SettlementSim& sim) {
  std::uint64_t hash = 1469598103934665603ull;
  for (const tf::Settlement& s : sim.settlements()) {
    hash = mix(hash, s.id);
    hash = mix(hash, hashFloat(s.x));
    hash = mix(hash, hashFloat(s.y));
    hash = mix(hash, static_cast<std::uint64_t>(s.owner));
    hash = mix(hash, hashFloat(s.pop));
    hash = mix(hash, hashFloat(s.food));
    hash = mix(hash, hashFloat(s.housing));
    hash = mix(hash, hashFloat(s.sanitation));
    hash = mix(hash, hashFloat(s.defense));
    hash = mix(hash, hashFloat(s.wealth));
    for (const tf::f32 stock : s.stock) {
      hash = mix(hash, hashFloat(stock));
    }
    hash = mix(hash, hashFloat(s.satisfaction));
    hash = mix(hash, s.alive ? 1u : 0u);
  }
  // routes() has no const overload in SettlementSim; this loop only reads.
  for (const tf::TradeRoute& route : const_cast<tf::SettlementSim&>(sim).routes()) {
    hash = mix(hash, route.id);
    hash = mix(hash, route.a);
    hash = mix(hash, route.b);
    hash = mix(hash, hashFloat(route.wealth));
    hash = mix(hash, hashFloat(route.distance));
    hash = mix(hash, route.blocked ? 1u : 0u);
  }
  return hash;
}

std::uint64_t hashPolitics(const tf::FactionSystem& sim) {
  std::uint64_t hash = 1469598103934665603ull;
  // kingdoms() has no const overload in FactionSystem; this loop only reads.
  for (const tf::Kingdom& k : const_cast<tf::FactionSystem&>(sim).kingdoms()) {
    hash = mix(hash, k.id);
    hash = hashString(hash, k.name);
    hash = mix(hash, static_cast<std::uint64_t>(k.government));
    hash = mix(hash, hashFloat(k.legitimacy));
    hash = mix(hash, hashFloat(k.treasury));
    hash = mix(hash, hashFloat(k.prestige));
    hash = mix(hash, k.rulerFamily);
    hash = mix(hash, k.families.size());
    for (const std::uint64_t id : k.families) {
      hash = mix(hash, id);
    }
    hash = mix(hash, hashFloat(k.taxRate));
    hash = mix(hash, hashFloat(k.militaryBudget));
    hash = mix(hash, k.alive ? 1u : 0u);
    hash = mix(hash, k.inRebellion ? 1u : 0u);
    hash = mix(hash, k.vassal ? 1u : 0u);
    hash = mix(hash, k.overlord);
    hash = mix(hash, hashFloat(k.vassalLoyalty));
  }

  std::vector<std::pair<std::uint64_t, const tf::Family*>> families;
  for (const auto& entry : sim.families()) {
    families.emplace_back(entry.first, &entry.second);
  }
  std::sort(families.begin(), families.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& entry : families) {
    const tf::Family& family = *entry.second;
    hash = mix(hash, family.id);
    hash = hashString(hash, family.name);
    hash = mix(hash, hashFloat(family.wealth));
    hash = mix(hash, hashFloat(family.prestige));
    hash = mix(hash, hashFloat(family.ideology.authoritarian));
    hash = mix(hash, hashFloat(family.ideology.militarist));
    hash = mix(hash, hashFloat(family.ideology.traditionalist));
    hash = mix(hash, family.grievances.size());
    for (const tf::Grievance& grievance : family.grievances) {
      hash = hashString(hash, grievance.text);
      hash = mix(hash, static_cast<std::uint64_t>(grievance.targetKingdom));
      hash = mix(hash, static_cast<std::uint64_t>(grievance.year));
      hash = mix(hash, hashFloat(grievance.weight));
    }
    hash = hashString(hash, family.office);
    hash = mix(hash, family.kingdom);
  }

  std::vector<std::pair<std::pair<std::uint64_t, std::uint64_t>,
                        const tf::Relations*>>
      relations;
  for (const auto& entry : sim.diplomacy().allRelations()) {
    relations.emplace_back(entry.first, &entry.second);
  }
  std::sort(relations.begin(), relations.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& entry : relations) {
    hash = mix(hash, entry.first.first);
    hash = mix(hash, entry.first.second);
    hash = mix(hash, hashFloat(entry.second->trust));
    hash = mix(hash, hashFloat(entry.second->fear));
    hash = mix(hash, hashFloat(entry.second->respect));
    hash = mix(hash, entry.second->atWar ? 1u : 0u);
  }
  return hash;
}

std::uint64_t hashControl(const tf::ControlField& control) {
  std::uint64_t hash = 1469598103934665603ull;
  hash = mix(hash, static_cast<std::uint64_t>(control.width()));
  hash = mix(hash, static_cast<std::uint64_t>(control.height()));
  hash = mix(hash, static_cast<std::uint64_t>(control.kingdomCount()));
  for (int kingdom = 0; kingdom < control.kingdomCount(); ++kingdom) {
    for (int index = 0; index < control.width() * control.height(); ++index) {
      hash = mix(hash, hashFloat(control.get(kingdom, index)));
    }
  }
  return hash;
}

std::uint64_t hashWar(const tf::WarSim& war) {
  std::uint64_t hash = 1469598103934665603ull;
  hash = mix(hash, war.seed());
  for (const tf::Army& army : war.armies()) {
    hash = mix(hash, army.id);
    hash = mix(hash, static_cast<std::uint64_t>(army.owner));
    hash = mix(hash, static_cast<std::uint64_t>(army.kind));
    hash = mix(hash, hashFloat(army.x));
    hash = mix(hash, hashFloat(army.y));
    hash = mix(hash, hashFloat(army.hp));
    hash = mix(hash, hashFloat(army.morale));
    hash = mix(hash, hashFloat(army.supply));
    hash = mix(hash, hashFloat(army.attack));
    hash = mix(hash, hashFloat(army.speed));
    hash = mix(hash, static_cast<std::uint64_t>(army.goal.x));
    hash = mix(hash, static_cast<std::uint64_t>(army.goal.y));
    hash = mix(hash, army.alive ? 1u : 0u);
  }
  return hash;
}

struct State {
  tf::World world{64, 64};
  tf::SettlementSim settlements{1234u};
  tf::FactionSystem politics{4321u};
  tf::ControlField control{world, 2};
  tf::WarSim war{999u};
  int tick = 0;
  tf::f32 sunPhase = 0.f;
};

State buildState() {
  State state;
  state.world.generate(4242u);

  // Exercise every persisted tile field, including the rarely set ones.
  for (int y = 0; y < state.world.height(); y += 5) {
    for (int x = 0; x < state.world.width(); x += 7) {
      tf::Tile* tile = state.world.tileAt(x, y);
      tile->resources = 0x1234u + static_cast<tf::u32>(x);
      tile->infrastructure = static_cast<tf::u16>(0x55 + y);
      tile->owner = (x + y) % 2;
      tile->control = 0.0123f + 0.001f * static_cast<tf::f32>(x);
      tile->culturalInfluence = 0.2345f + 0.002f * static_cast<tf::f32>(y);
      tile->flow = 0.3456f + 0.003f * static_cast<tf::f32>(x + y);
      tile->river = static_cast<tf::u8>((x + y) & 1u);
      tile->plate = static_cast<tf::u8>((x / 8) % 4);
    }
  }

  tf::Settlement& a = state.settlements.spawn(state.world, 10.25f, 12.5f, 0, 123.456f);
  tf::Settlement& b = state.settlements.spawn(state.world, 20.75f, 18.125f, 1, 87.5f);
  tf::Settlement& c = state.settlements.spawn(state.world, 48.5f, 50.25f, 1, 64.25f);
  for (std::size_t i = 0; i < a.stock.size(); ++i) {
    a.stock[i] = 0.125f * static_cast<tf::f32>(i + 1);
    b.stock[i] = 1.75f * static_cast<tf::f32>(i + 3);
    c.stock[i] = 0.0625f * static_cast<tf::f32>(i + 7);
  }
  tf::TradeRoute& route = state.settlements.link(a.id, b.id);
  route.wealth = 3.75f;
  route.distance = 17.125f;

  tf::Kingdom& north =
      state.politics.spawnKingdom("Aurora North", tf::Government::Monarchy, 1u);
  tf::Kingdom& south = state.politics.spawnKingdom(
      "Beta \"Free\" Republic", tf::Government::Republic, 2u);
  tf::Family& houseA = state.politics.spawnFamily(
      north.id, "House Vale", tf::Ideology{0.2f, -0.3f, 0.4f}, 80.f, 60.f);
  tf::Family& houseB = state.politics.spawnFamily(
      north.id, "House Mill", tf::Ideology{-0.1f, 0.25f, 0.5f}, 45.f, 55.f);
  tf::Family& houseC = state.politics.spawnFamily(
      south.id, "House O'Neil", tf::Ideology{0.7f, 0.1f, -0.2f}, 30.f, 20.f);
  state.politics.assignOffice(north.id, houseA.id, "Chancellor");
  state.politics.addGrievance(houseB.id, "Lost honour",
                              static_cast<int>(south.id), 2, 0.5f);
  state.politics.addGrievance(houseC.id, "Bread & taxes",
                              static_cast<int>(north.id), 4, 1.25f);
  north.legitimacy = 0.73f;
  north.treasury = 123.456f;
  north.prestige = 61.5f;
  north.taxRate = 0.125f;
  north.militaryBudget = 0.3125f;
  south.legitimacy = 0.41f;
  south.vassal = true;
  south.overlord = north.id;
  south.vassalLoyalty = 0.8125f;
  tf::Relations& rel = state.politics.diplomacy().relation(north.id, south.id);
  rel.trust = 0.3125f;
  rel.fear = 0.625f;
  rel.respect = 0.4375f;
  rel.atWar = true;

  state.control.radiate(0, 12.f, 14.f, 0.9f, 6.f);
  state.control.radiate(1, 48.f, 50.f, 0.85f, 7.f);
  state.control.set(0, 5, 0.123456789f);
  state.control.set(1, 4095, 0.987654321f);

  tf::Army& first = state.war.spawn(0, tf::UnitKind::Infantry, 12.5f, 14.25f);
  tf::Army& second = state.war.spawn(1, tf::UnitKind::Cavalry, 48.75f, 50.5f);
  state.war.moveTo(first.id, tf::Vec2i{20, 22}, state.world);
  state.war.moveTo(second.id, tf::Vec2i{40, 42}, state.world);
  first.hp = 27.5f;
  first.morale = 0.63f;
  first.supply = 0.8125f;
  first.attack = 4.25f;
  first.speed = 1.75f;
  second.hp = 19.25f;
  second.morale = 0.51f;
  second.supply = 0.375f;
  second.alive = false;

  (void)c;
  state.tick = 12345;
  state.sunPhase = 0.37123456f;
  return state;
}

bool fileExists(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return static_cast<bool>(in);
}

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

void writeFile(const std::string& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

void clearFiles() {
  for (const std::string& path : {kPath, kTmp, kBadVersion, kTruncated,
                                  kFuture, kWrongSize}) {
    std::remove(path.c_str());
  }
}

struct EmptyTarget {
  tf::World world{64, 64};
  tf::SettlementSim settlements{7u};
  tf::FactionSystem politics{8u};
  tf::ControlField control{world, 3};
  tf::WarSim war{11u};
  int tick = -1;
  tf::f32 sunPhase = -1.f;
};

template <class Expected, class Actual>
bool hashesMatch(const Expected& expected, const Actual& actual) {
  return hashWorld(expected.world) == hashWorld(actual.world) &&
         hashSettlements(expected.settlements) ==
             hashSettlements(actual.settlements) &&
         hashPolitics(expected.politics) == hashPolitics(actual.politics) &&
         hashControl(expected.control) == hashControl(actual.control) &&
         hashWar(expected.war) == hashWar(actual.war) &&
         expected.tick == actual.tick &&
         std::bit_cast<std::uint32_t>(expected.sunPhase) ==
             std::bit_cast<std::uint32_t>(actual.sunPhase);
}

void reportComponentHashes(const char* label, const EmptyTarget& state) {
  std::cout << label << " hashes: world=" << hashWorld(state.world)
            << " settlements=" << hashSettlements(state.settlements)
            << " politics=" << hashPolitics(state.politics)
            << " control=" << hashControl(state.control)
            << " war=" << hashWar(state.war) << " tick=" << state.tick
            << " sun=" << std::bit_cast<std::uint32_t>(state.sunPhase) << '\n';
}

void testRoundTrip() {
  State source = buildState();
  CHECK(tf::SaveGame::save(kPath, source.world, source.settlements,
                           source.politics, source.control, source.war,
                           source.tick, source.sunPhase));
  CHECK(fileExists(kPath));
  CHECK(!fileExists(kTmp));  // atomic write: no .tmp left after success

  EmptyTarget target;
  const bool ok = tf::SaveGame::load(kPath, target.world, target.settlements,
                                     target.politics, target.control,
                                     target.war, target.tick,
                                     target.sunPhase);
  CHECK(ok);
  CHECK(hashesMatch(source, target));
  CHECK(target.world.seed() == source.world.seed());
  CHECK(target.politics.seed() == source.politics.seed());
  CHECK(target.war.seed() == source.war.seed());
  CHECK(target.control.kingdomCount() == 2);
  CHECK(tf::SaveGame::lastError().empty());
}

void testVersionMismatch() {
  writeFile(kBadVersion, "TFV2\nEND\n");
  EmptyTarget target;
  CHECK(!tf::SaveGame::load(kBadVersion, target.world, target.settlements,
                            target.politics, target.control, target.war,
                            target.tick, target.sunPhase));
  CHECK(!tf::SaveGame::lastError().empty());
}

void testTruncatedFile() {
  std::string text = readFile(kPath);
  const std::size_t end = text.rfind("END\n");
  CHECK(end != std::string::npos);
  if (end != std::string::npos) {
    text.erase(end);
  }
  writeFile(kTruncated, text);
  EmptyTarget target;
  CHECK(!tf::SaveGame::load(kTruncated, target.world, target.settlements,
                            target.politics, target.control, target.war,
                            target.tick, target.sunPhase));
  CHECK(!tf::SaveGame::lastError().empty());
}

void testWrongSizeWorld() {
  State source = buildState();
  CHECK(tf::SaveGame::save(kWrongSize, source.world, source.settlements,
                           source.politics, source.control, source.war,
                           source.tick, source.sunPhase));

  tf::World wrong(128, 128);
  const std::uint64_t before = hashWorld(wrong);
  tf::SettlementSim settlements{7u};
  tf::FactionSystem politics{8u};
  tf::ControlField control(wrong, 3);
  tf::WarSim war{11u};
  int tick = -1;
  tf::f32 sun = -1.f;
  CHECK(!tf::SaveGame::load(kWrongSize, wrong, settlements, politics, control,
                            war, tick, sun));
  CHECK(!tf::SaveGame::lastError().empty());
  CHECK(hashWorld(wrong) == before);  // target left unchanged
}

void testFutureSectionSkipped() {
  std::string text = readFile(kPath);
  const std::size_t end = text.rfind("END\n");
  CHECK(end != std::string::npos);
  if (end != std::string::npos) {
    text.insert(end, "FUTURE foo bar \"baz qux\"\n");
  }
  writeFile(kFuture, text);

  // Compare two loads of equivalent files (with and without the unknown
  // section) rather than rebuilding the source state: generation uses libm and
  // can differ by one ULP across CI architectures.
  EmptyTarget original;
  CHECK(tf::SaveGame::load(kPath, original.world, original.settlements,
                           original.politics, original.control, original.war,
                           original.tick, original.sunPhase));
  EmptyTarget target;
  CHECK(tf::SaveGame::load(kFuture, target.world, target.settlements,
                           target.politics, target.control, target.war,
                           target.tick, target.sunPhase));
  if (!hashesMatch(original, target)) {
    reportComponentHashes("original", original);
    reportComponentHashes("future", target);
  }
  CHECK(hashesMatch(original, target));
}

}  // namespace

int main() {
  clearFiles();
  testRoundTrip();
  testVersionMismatch();
  testTruncatedFile();
  testWrongSizeWorld();
  testFutureSectionSkipped();
  clearFiles();

  if (failures == 0) {
    std::cout << "ALL SAVE TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " SAVE TEST(S) FAILED\n";
  return 1;
}
