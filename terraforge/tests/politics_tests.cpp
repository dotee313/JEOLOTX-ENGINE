#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <unordered_map>
#include <vector>

#include "terraforge/pol/Diplomacy.hpp"
#include "terraforge/pol/Faction.hpp"
#include "terraforge/pol/Ideology.hpp"
#include "terraforge/pol/Kingdom.hpp"
#include "terraforge/pol/PoliticsSim.hpp"
#include "terraforge/pol/Satisfaction.hpp"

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

std::uint64_t hashFloat(float value) {
  return static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value));
}

std::uint64_t hashState(tf::FactionSystem& sim) {
  std::uint64_t hash = 1469598103934665603ull;
  const auto mix = [&hash](std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
  };

  for (const tf::Kingdom& k : sim.kingdoms()) {
    mix(k.id);
    mix(hashFloat(k.legitimacy));
    mix(hashFloat(k.treasury));
    mix(hashFloat(k.prestige));
    mix(hashFloat(k.taxRate));
    mix(hashFloat(k.militaryBudget));
    mix(static_cast<std::uint64_t>(k.government));
    mix(k.alive ? 1u : 0u);
    mix(k.inRebellion ? 1u : 0u);
    mix(k.vassal ? 1u : 0u);
    mix(hashFloat(k.vassalLoyalty));
    mix(k.families.size());
  }
  for (std::uint64_t id = 1; id <= 2; ++id) {
    const tf::Family* f = sim.family(id);
    if (f == nullptr) {
      mix(0u);
      continue;
    }
    mix(f->id);
    mix(hashFloat(f->wealth));
    mix(hashFloat(f->prestige));
    mix(hashFloat(f->ideology.authoritarian));
    mix(hashFloat(f->ideology.militarist));
    mix(hashFloat(f->ideology.traditionalist));
    mix(hashFloat(static_cast<float>(f->grievances.size())));
    mix(f->office.size());
    for (const char ch : f->office) {
      mix(static_cast<unsigned char>(ch));
    }
  }
  const tf::Diplomacy& diplomacy = sim.diplomacy();
  const tf::Relations* rel = diplomacy.relation(1, 2);
  if (rel != nullptr) {
    mix(hashFloat(rel->trust));
    mix(hashFloat(rel->fear));
    mix(hashFloat(rel->respect));
    mix(rel->atWar ? 1u : 0u);
    mix(hashFloat(diplomacy.coalitionRisk(1)));
  } else {
    mix(0u);
  }
  return hash;
}

bool contains(const std::vector<std::uint64_t>& values, std::uint64_t wanted) {
  return std::find(values.begin(), values.end(), wanted) != values.end();
}

void testSpawnAndOffice() {
  tf::FactionSystem sim(1337u);
  tf::Kingdom& k = sim.spawnKingdom("Aurora", tf::Government::Monarchy, 1u);
  const tf::Ideology ide{0.2f, 0.3f, 0.4f};
  tf::Family& f = sim.spawnFamily(k.id, "House Vale", ide, 80.f, 60.f);

  CHECK(f.id == 1u);
  CHECK(sim.family(f.id) != nullptr);
  CHECK(sim.family(f.id)->name == "House Vale");
  CHECK(sim.kingdom(k.id) != nullptr);
  CHECK(sim.kingdom(k.id)->name == "Aurora");
  CHECK(sim.kingdom(k.id)->rulerFamily == 1u);
  CHECK(sim.kingdom(k.id)->families.size() == 1u);
  CHECK(sim.family(f.id)->ideology.traditionalist == 0.4f);
  CHECK(sim.seed() == 1337u);

  sim.assignOffice(k.id, f.id, "Chancellor");
  CHECK(sim.family(f.id)->office == "Chancellor");
  CHECK(sim.kingdom(k.id)->families[0] == f.id);
  CHECK(sim.kingdom(999u) == nullptr);
  CHECK(sim.family(999u) == nullptr);
}

void testSatisfaction() {
  tf::FactionSystem sim(9u);
  const std::uint64_t kid =
      sim.spawnKingdom("Breadland", tf::Government::Monarchy, 0u).id;
  (void)sim.spawnFamily(kid, "House Mill", tf::Ideology{}, 50.f, 50.f);

  std::unordered_map<std::uint64_t, tf::KingdomMetrics> metrics;
  metrics[kid] = tf::KingdomMetrics{.foodSecurity = 0.85f,
                                    .taxBurden = 0.10f,
                                    .culturalCohesion = 0.70f,
                                    .corruption = 0.05f};
  sim.tick(0.01f, metrics);
  const float goodPeasant = sim.satisfaction(kid, 0, true);

  metrics[kid].foodSecurity = 0.08f;
  metrics[kid].taxBurden = 0.65f;
  sim.tick(0.01f, metrics);
  const float badPeasant = sim.satisfaction(kid, 0, true);
  CHECK(badPeasant < goodPeasant - 0.20f);
  CHECK(sim.satisfaction(kid, 0, false) < sim.satisfaction(kid, 0, true));

  metrics[kid].foodSecurity = 0.80f;
  metrics[kid].taxBurden = 0.10f;
  metrics[kid].corruption = 0.05f;
  sim.tick(0.01f, metrics);
  const float honestMerchant = sim.satisfaction(kid, 1, true);

  metrics[kid].corruption = 0.90f;
  sim.tick(0.01f, metrics);
  const float grimMerchant = sim.satisfaction(kid, 1, true);
  CHECK(grimMerchant < honestMerchant - 0.15f);

  bool allInRange = true;
  for (int socialClass = 0; socialClass < 4; ++socialClass) {
    for (const bool core : {true, false}) {
      const float value = sim.satisfaction(kid, socialClass, core);
      if (!(value >= 0.f && value <= 1.f)) {
        allInRange = false;
      }
    }
  }
  CHECK(allInRange);
  CHECK(sim.satisfaction(kid, -1, true) == 0.f);
  CHECK(sim.satisfaction(999u, 0, true) == 0.f);
}

void testMonarchyCollapse() {
  tf::FactionSystem sim(21u);
  const std::uint64_t kid =
      sim.spawnKingdom("Famine Crown", tf::Government::Monarchy, 1u).id;
  const std::uint64_t fid =
      sim.spawnFamily(kid, "Poor King", tf::Ideology{}, 0.f, 10.f).id;
  CHECK(fid == 1u);

  tf::Kingdom& k = sim.kingdoms()[0];
  k.legitimacy = 0.12f;
  k.prestige = 12.f;

  const tf::KingdomMetrics metrics{.foodSecurity = 0.10f,
                                   .taxBurden = 0.55f,
                                   .warExhaustion = 0.20f,
                                   .culturalCohesion = 0.45f,
                                   .corruption = 0.30f,
                                   .heirStrength = 0.08f};

  CHECK(!sim.diplomacy().relation(kid, 4242u).atWar);
  CHECK(!sim.kingdom(kid)->inRebellion);
  CHECK(sim.evaluateRevolution(kid, metrics));
  CHECK(!sim.kingdom(kid)->alive);
  CHECK(sim.kingdom(kid)->inRebellion);
  CHECK(sim.kingdom(kid)->legitimacy == 0.f);
  CHECK(!sim.evaluateRevolution(kid, metrics));
}

void testRepublicCollapse() {
  tf::FactionSystem sim(22u);
  const std::uint64_t kid =
      sim.spawnKingdom("Stalled Republic", tf::Government::Republic, 0u).id;
  tf::Kingdom& k = sim.kingdoms()[0];
  k.legitimacy = 0.18f;
  k.treasury = 8.f;
  k.taxRate = 0.40f;
  k.prestige = 30.f;

  const tf::KingdomMetrics metrics{.foodSecurity = 0.20f,
                                   .taxBurden = 0.35f,
                                   .warExhaustion = 0.50f,
                                   .culturalCohesion = 0.30f,
                                   .corruption = 0.80f};
  CHECK(sim.evaluateRevolution(kid, metrics));
  CHECK(!sim.kingdom(kid)->alive);
  CHECK(sim.kingdom(kid)->inRebellion);
}

void testJuntaAndTheocracyRisks() {
  tf::FactionSystem sim(33u);
  const std::uint64_t junta =
      sim.spawnKingdom("Junta", tf::Government::Junta, 0u).id;
  sim.kingdoms()[0].legitimacy = 0.30f;

  tf::KingdomMetrics wins{.warExhaustion = 0.1f, .victories = 2.f, .defeats = 0.f};
  tf::KingdomMetrics losses{.warExhaustion = 0.85f, .victories = 0.f, .defeats = 4.f};
  const float lowCoup = tf::pol_detail::coupRisk(wins, 0.30f);
  const float highCoup = tf::pol_detail::coupRisk(losses, 0.30f);
  CHECK(highCoup > lowCoup + 0.30f);
  CHECK(sim.evaluateRevolution(junta, losses));
  CHECK(!sim.kingdom(junta)->alive);

  const std::uint64_t theocracy =
      sim.spawnKingdom("Theocracy", tf::Government::Theocracy, 0u).id;
  sim.kingdoms()[1].legitimacy = 0.30f;

  tf::KingdomMetrics fractured{.foodSecurity = 0.50f,
                               .taxBurden = 0.10f,
                               .warExhaustion = 0.10f,
                               .culturalCohesion = 0.15f,
                               .corruption = 0.20f};
  const std::unordered_map<std::uint64_t, tf::KingdomMetrics> record{
      {theocracy, fractured}};
  sim.tick(0.01f, record);
  const float clergy = sim.satisfaction(theocracy, 3, true);
  const float highHeresy =
      tf::pol_detail::heresyRisk(fractured, clergy, 0.30f);
  tf::KingdomMetrics united = fractured;
  united.culturalCohesion = 0.90f;
  const float lowHeresy = tf::pol_detail::heresyRisk(united, clergy, 0.30f);
  CHECK(highHeresy > lowHeresy + 0.30f);
  CHECK(sim.evaluateRevolution(theocracy, fractured));
  CHECK(!sim.kingdom(theocracy)->alive);
}

void testContagion() {
  tf::FactionSystem sim(41u);
  const std::uint64_t origin =
      sim.spawnKingdom("Origin", tf::Government::Monarchy, 0u).id;
  const std::uint64_t nearA =
      sim.spawnKingdom("Near A", tf::Government::Monarchy, 0u).id;
  const std::uint64_t nearB =
      sim.spawnKingdom("Near B", tf::Government::Monarchy, 0u).id;
  const std::uint64_t distant =
      sim.spawnKingdom("Distant", tf::Government::Republic, 0u).id;

  const tf::Ideology radical{0.7f, 0.6f, 0.5f};
  const tf::Ideology loyal{-0.8f, -0.7f, -0.6f};
  for (const std::uint64_t id : {origin, nearA, nearB}) {
    const std::uint64_t fid =
        sim.spawnFamily(id, "Radical", radical, 50.f, 50.f).id;
    sim.addGrievance(fid, "Bread", static_cast<int>(origin), 3, 1.f);
  }
  const std::uint64_t loyalFamily =
      sim.spawnFamily(distant, "Loyal", loyal, 50.f, 50.f).id;
  sim.addGrievance(loyalFamily, "Border", static_cast<int>(distant), 3, 1.f);

  const std::vector<std::uint64_t> spread = sim.spreadRevolution(origin);
  CHECK(spread.size() > 1u);
  CHECK(contains(spread, nearA));
  CHECK(contains(spread, nearB));
  CHECK(!contains(spread, origin));
  CHECK(!contains(spread, distant));
  CHECK(sim.spreadRevolution(origin, 1.01f).empty());
  CHECK(sim.spreadRevolution(999u).empty());
}

void testDiplomacy() {
  tf::FactionSystem sim(55u);
  const std::uint64_t a = sim.spawnKingdom("Alpha", tf::Government::Monarchy, 0u).id;
  const std::uint64_t b = sim.spawnKingdom("Beta", tf::Government::Monarchy, 0u).id;
  const std::uint64_t c = sim.spawnKingdom("Gamma", tf::Government::Republic, 0u).id;
  for (tf::Kingdom& k : sim.kingdoms()) {
    k.legitimacy = 0.80f;
  }

  tf::Diplomacy& diplomacy = sim.diplomacy();
  tf::Relations& rel = diplomacy.relation(a, b);
  CHECK(rel.trust == 0.5f);
  CHECK(rel.fear == 0.1f);
  CHECK(rel.respect == 0.5f);
  rel.trust = 0.23f;
  CHECK(rel.fear == 0.1f);
  CHECK(rel.respect == 0.5f);
  CHECK(diplomacy.relation(b, a).trust == 0.23f);
  rel.trust = 0.5f;

  diplomacy.addCasus(a, b, tf::Casus::BorderIncident, 4);
  CHECK(diplomacy.hasCasus(a, b));
  CHECK(diplomacy.hasCasus(b, a));
  CHECK(!diplomacy.hasCasus(a, c));

  const float beforeJustWar = sim.kingdom(a)->legitimacy;
  const float riskBefore = diplomacy.coalitionRisk(a);
  CHECK(diplomacy.declareWar(a, b, sim.kingdoms()[0], sim.kingdoms()[1]));
  CHECK(sim.kingdom(a)->legitimacy == beforeJustWar);
  CHECK(diplomacy.relation(a, b).atWar);
  CHECK(!diplomacy.declareWar(a, b, sim.kingdoms()[0], sim.kingdoms()[1]));
  diplomacy.makePeace(a, b);
  CHECK(!diplomacy.relation(a, b).atWar);

  const float beforeUnjustWar = sim.kingdom(a)->legitimacy;
  CHECK(diplomacy.declareWar(a, c, sim.kingdoms()[0], sim.kingdoms()[2]));
  CHECK(sim.kingdom(a)->legitimacy < beforeUnjustWar);
  CHECK(diplomacy.coalitionRisk(a) > riskBefore);
  CHECK(diplomacy.relation(a, c).fear > 0.1f);
}

void testVassals() {
  tf::FactionSystem sim(63u);
  const std::uint64_t lord =
      sim.spawnKingdom("Empire", tf::Government::Monarchy, 0u).id;
  const std::uint64_t vassalState =
      sim.spawnKingdom("Client", tf::Government::Monarchy, 0u).id;

  tf::Kingdom& lordKingdom = sim.kingdoms()[0];
  tf::Kingdom& vassal = sim.kingdoms()[1];
  lordKingdom.treasury = 50.f;
  vassal.vassal = true;
  vassal.overlord = lord;
  vassal.vassalLoyalty = 0.80f;
  vassal.treasury = 100.f;
  vassal.taxRate = 0.f;
  vassal.militaryBudget = 1.f;

  std::unordered_map<std::uint64_t, tf::KingdomMetrics> metrics;
  const tf::KingdomMetrics poor{.foodSecurity = 0.20f,
                                .taxBurden = 0.10f,
                                .culturalCohesion = 0.60f};
  metrics[lord] = poor;
  metrics[vassalState] = poor;

  const float lordBefore = lordKingdom.treasury;
  const float vassalBefore = vassal.treasury;
  sim.tick(1.f, metrics);
  CHECK(lordKingdom.treasury > lordBefore);
  CHECK(vassal.treasury < vassalBefore);
  CHECK(vassal.vassal);
  CHECK(vassal.vassalLoyalty < 0.80f);

  vassal.vassalLoyalty = 0.10f;
  sim.tick(1.f, metrics);
  CHECK(vassal.inRebellion);
  CHECK(!vassal.vassal);
  CHECK(vassal.overlord == 0u);
}

void testDeterminism() {
  const auto build = [](unsigned seed) {
    tf::FactionSystem sim(seed);
    const std::uint64_t north =
        sim.spawnKingdom("North", tf::Government::Monarchy, 1u).id;
    const std::uint64_t south =
        sim.spawnKingdom("South", tf::Government::Republic, 2u).id;
    const std::uint64_t first =
        sim.spawnFamily(north, "House A", tf::Ideology{0.2f, 0.4f, 0.6f}, 70.f, 55.f).id;
    const std::uint64_t second =
        sim.spawnFamily(south, "House B", tf::Ideology{-0.3f, 0.1f, 0.2f}, 40.f, 30.f).id;
    sim.assignOffice(north, first, "general");
    sim.addGrievance(second, "Taxes", static_cast<int>(north), 3, 1.2f);
    sim.kingdoms()[0].taxRate = 0.12f;
    sim.kingdoms()[1].taxRate = 0.20f;
    sim.diplomacy().addCasus(north, south, tf::Casus::Insult, 4);

    std::unordered_map<std::uint64_t, tf::KingdomMetrics> metrics;
    metrics[north] = tf::KingdomMetrics{.foodSecurity = 0.65f,
                                        .taxBurden = 0.12f,
                                        .culturalCohesion = 0.70f,
                                        .heirStrength = 0.55f};
    metrics[south] = tf::KingdomMetrics{.foodSecurity = 0.60f,
                                        .taxBurden = 0.20f,
                                        .culturalCohesion = 0.55f,
                                        .corruption = 0.25f};
    for (int year = 0; year < 200; ++year) {
      sim.tick(1.f, metrics);
    }
    return sim;
  };

  tf::FactionSystem first = build(9001u);
  tf::FactionSystem second = build(9001u);
  tf::FactionSystem other = build(9002u);
  CHECK(hashState(first) == hashState(second));
  CHECK(hashState(first) != hashState(other));
}

}  // namespace

int main() {
  testSpawnAndOffice();
  testSatisfaction();
  testMonarchyCollapse();
  testRepublicCollapse();
  testJuntaAndTheocracyRisks();
  testContagion();
  testDiplomacy();
  testVassals();
  testDeterminism();

  if (failures == 0) {
    std::cout << "ALL POLITICS TESTS PASSED\n";
    return 0;
  }
  std::cerr << failures << " POLITICS TEST(S) FAILED\n";
  return 1;
}
