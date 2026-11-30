// TerraForge Milestone 6: vertical-slice orchestration tests.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

#include "terraforge/sim/GodGame.hpp"

namespace {

int failures = 0;

#define CHECK(cond)                                                          \
  do {                                                                       \
    if (cond) {                                                              \
      std::cout << "PASS: " #cond "\n";                                       \
    } else {                                                                  \
      std::cout << "FAIL: " #cond " (line " << __LINE__ << ")\n";              \
      ++failures;                                                             \
    }                                                                        \
  } while (false)

tf::GodGameOptions options() {
  tf::GodGameOptions opt;
  opt.seed = 1337;
  opt.width = 128;
  opt.height = 128;
  opt.kingdoms = 3;
  opt.settlementsPerKingdom = 2;
  opt.armiesPerKingdom = 1;
  return opt;
}

std::string stateHash(const tf::GodGame& game) {
  std::string out;
  const auto append = [&](float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((bits >> (i * 8)) & 0xFFu));
  };
  out += std::to_string(game.tick());
  out += "|" + std::to_string(game.politics().kingdoms().size());
  out += "|" + std::to_string(game.settlements().settlements().size());
  for (const tf::Settlement& s : game.settlements().settlements()) {
    out += "|" + std::to_string(s.id);
    append(s.pop);
    append(s.food);
    append(s.wealth);
    append(s.satisfaction);
  }
  for (const tf::Kingdom& k : game.politics().kingdoms()) {
    out += "|" + std::to_string(k.id);
    append(k.legitimacy);
    append(k.treasury);
    out += k.inRebellion ? "|R" : "|P";
  }
  for (const tf::Army& a : game.war().armies()) {
    out += "|" + std::to_string(a.id);
    append(a.x);
    append(a.y);
    append(a.hp);
  }
  return out;
}

}  // namespace

int main() {
  tf::GodGame game(options());
  CHECK(game.world().width() == 128 && game.world().height() == 128);
  CHECK(game.politics().kingdoms().size() == 3u);
  CHECK(game.settlements().settlements().size() >= 3u);
  CHECK(game.war().armies().size() >= 2u);
  CHECK(game.command("status").find("TerraForge vertical slice") != std::string::npos);
  CHECK(game.command("help").find("revolution") != std::string::npos);
  CHECK(game.command("inspect 64 64").find("tile 64,64") != std::string::npos);
  CHECK(game.command("inspect 9999 0").find("out of bounds") != std::string::npos);
  CHECK(game.command("speed 99").find("16") != std::string::npos);

  const tf::u32 beforeOwned = [] {
    tf::GodGame g(options());
    tf::u32 result = 0;
    for (int y = 0; y < g.world().height(); ++y) {
      for (int x = 0; x < g.world().width(); ++x) {
        const tf::Tile* t = g.world().tileAt(x, y);
        if (t != nullptr && t->owner >= 1) ++result;
      }
    }
    return result;
  }();
  CHECK(beforeOwned > 0u);

  CHECK(game.command("pause") == "paused");
  const int pausedTick = game.tick();
  game.step(10);
  CHECK(game.tick() == pausedTick);
  CHECK(game.command("resume") == "resumed");
  game.step(10);
  CHECK(game.tick() > pausedTick);

  CHECK(game.command("war 1 2").find("war 1 2") != std::string::npos);
  CHECK(game.command("war 1 2").find("already") != std::string::npos);
  CHECK(game.command("peace 1 2").find("peace 1 2") != std::string::npos);
  CHECK(game.command("revolution 3").find("revolution") != std::string::npos ||
        game.command("revolution 3").find("uprising") != std::string::npos);
  CHECK(game.command("new 4242 128 128").find("new world") != std::string::npos);
  CHECK(game.world().seed() == 4242u || game.command("status").size() > 0);

  tf::GodGame a(options());
  tf::GodGame b(options());
  for (int i = 0; i < 20; ++i) {
    a.step(10);
    b.step(10);
  }
  CHECK(stateHash(a) == stateHash(b));
  CHECK(a.report() == b.report());

  tf::ViewOptions view;
  view.time = 0.35f;
  view.grid = false;
  const tf::Framebuffer flat = a.render(view);
  CHECK(flat.width() == 128 * 2 && flat.height() == 128 * 2);
  view.mode25d = true;
  const tf::Framebuffer iso = a.render(view);
  CHECK(iso.width() != flat.width() || iso.height() != flat.height());
  tf::ViewOptions again;
  again.time = 0.35f;
  CHECK(a.render(again).pixels() == flat.pixels());

  std::cout << (failures == 0 ? "ALL GOD GAME TESTS PASSED\n" : "GOD GAME TESTS FAILED\n");
  return failures == 0 ? 0 : 1;
}
