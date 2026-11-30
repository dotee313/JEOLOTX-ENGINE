#ifndef TERRAFORGE_SIM_GODGAME_HPP
#define TERRAFORGE_SIM_GODGAME_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "terraforge/core/Types.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/pol/Kingdom.hpp"
#include "terraforge/pol/PoliticsSim.hpp"
#include "terraforge/render/BitmapFont.hpp"
#include "terraforge/render/BorderRenderer.hpp"
#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/TileRenderer.hpp"
#include "terraforge/sim/SaveGame.hpp"
#include "terraforge/sim/SettlementSim.hpp"
#include "terraforge/sim/SimScheduler.hpp"
#include "terraforge/sim/WarSim.hpp"
#include "terraforge/terrain/TerrainGenerator.hpp"

namespace tf {

struct GodGameOptions {
  unsigned seed = 1337u;
  int width = 256;
  int height = 256;
  int kingdoms = 4;
  int settlementsPerKingdom = 3;
  int armiesPerKingdom = 2;
};

/** Owns and orchestrates every simulation layer for the vertical slice. */
class GodGame {
 public:
  explicit GodGame(const GodGameOptions& opt = GodGameOptions())
      : options_(opt),
        world_(opt.width, opt.height),
        politics_(opt.seed),
        settlements_(opt.seed),
        war_(opt.seed),
        control_(world_, std::max(1, opt.kingdoms)),
        scheduler_(world_.chunkCols(), world_.chunkRows()) {
    TerrainGenerator generator;
    generator.generate(world_, opt.seed);
    colours_ = {0xFF3B6FE0u, 0xFFD93A3Au, 0xFF9A4FD1u, 0xFFE8832Eu,
                0xFF2FC4C4u, 0xFFD65FA6u, 0xFF44AA88u, 0xFFE8C52Eu};
    initialise();
  }

  World& world() { return world_; }
  const World& world() const { return world_; }
  SettlementSim& settlements() { return settlements_; }
  const SettlementSim& settlements() const { return settlements_; }
  FactionSystem& politics() { return politics_; }
  const FactionSystem& politics() const { return politics_; }
  WarSim& war() { return war_; }
  const WarSim& war() const { return war_; }
  ControlField& control() { return control_; }
  const ControlField& control() const { return control_; }
  int tick() const { return tick_; }
  f32 sunPhase() const { return sunPhase_; }
  bool paused() const { return paused_; }
  int speed() const { return speed_; }
  bool mode25d() const { return mode25d_; }
  f32 cameraX() const { return cameraX_; }
  f32 cameraY() const { return cameraY_; }
  void setCamera(f32 x, f32 y) { cameraX_ = x; cameraY_ = y; }

  void step(int count = 1) {
    for (int n = 0; n < count; ++n) {
      if (paused_) return;
      for (int s = 0; s < speed_; ++s) advanceOneTick();
    }
  }

  std::string command(const std::string& line) {
    std::istringstream in(line);
    std::string verb;
    if (!(in >> verb)) return "?";
    if (verb == "help") {
      return "status pause resume speed N war A B peace A B revolution A "
             "inspect X Y train OWNER KIND X Y move ARMY X Y build X Y "
             "time F mode 2d|25d save P load P camera X Y new SEED W H";
    }
    if (verb == "status") return report();
    if (verb == "pause") { paused_ = true; return "paused"; }
    if (verb == "resume") { paused_ = false; return "resumed"; }
    if (verb == "speed") {
      int v = 1; in >> v;
      speed_ = std::clamp(v, 1, 16);
      return "speed " + std::to_string(speed_);
    }
    if (verb == "time") {
      f32 v = sunPhase_; in >> v;
      sunPhase_ = std::fmod(std::max(0.f, v), 1.f);
      return "time " + std::to_string(sunPhase_);
    }
    if (verb == "mode") {
      std::string m; in >> m;
      mode25d_ = (m == "25d" || m == "iso");
      return mode25d_ ? "mode 25d" : "mode 2d";
    }
    if (verb == "camera") {
      f32 x = cameraX_, y = cameraY_;
      in >> x >> y;
      setCamera(x, y);
      return "camera moved";
    }
    if (verb == "war" || verb == "peace") {
      u64 a = 0, b = 0; in >> a >> b;
      Kingdom* ka = mutableKingdom(a);
      Kingdom* kb = mutableKingdom(b);
      if (ka == nullptr || kb == nullptr) return "war: unknown kingdom";
      bool ok = false;
      if (verb == "war") {
        politics_.diplomacy().addCasus(a, b, Casus::BorderIncident, tick_ / 400);
        ok = politics_.diplomacy().declareWar(a, b, *ka, *kb);
      } else {
        politics_.diplomacy().makePeace(a, b);
        ok = true;
      }
      return ok ? (verb + " " + std::to_string(a) + " " + std::to_string(b))
                : "war: already at war";
    }
    if (verb == "revolution") {
      u64 k = 0; in >> k;
      Kingdom* kingdom = mutableKingdom(k);
      if (kingdom == nullptr) return "revolution: unknown kingdom";
      // A god tool is allowed to inflame a realm: plant a grievance and strip
      // legitimacy, then let the political module decide from local conditions.
      kingdom->legitimacy = std::min(kingdom->legitimacy, 0.2f);
      if (const Family* ruler = politics_.family(kingdom->rulerFamily)) {
        politics_.addGrievance(ruler->id, "Starvation and usurped crown",
                               static_cast<int>(k), tick_, 1.f);
      }
      KingdomMetrics bad;
      bad.foodSecurity = 0.08f;
      bad.taxBurden = 0.85f;
      bad.warExhaustion = 0.7f;
      bad.heirStrength = 0.05f;
      bad.corruption = 0.8f;
      bad.culturalCohesion = 0.02f;
      bad.defeats = 4.f;
      const bool started = politics_.evaluateRevolution(k, bad);
      return started ? "revolution in " + std::to_string(k) : "no uprising";
    }
    if (verb == "inspect") {
      int x = 0, y = 0; in >> x >> y;
      const Tile* tile = world_.tileAt(x, y);
      if (tile == nullptr) return "inspect: out of bounds";
      std::ostringstream out;
      out << "tile " << x << "," << y << " elev " << round2(tile->elevation)
          << " wet " << round2(tile->moisture) << " biome " << int(tile->terrain)
          << " owner " << tile->owner << " ctrl " << round2(tile->control)
          << " river " << int(tile->river) << " flow " << round2(tile->flow);
      return out.str();
    }
    if (verb == "train") {
      int owner = 0, kind = 0; f32 x = 0.f, y = 0.f;
      in >> owner >> kind >> x >> y;
      UnitKind uk = static_cast<UnitKind>(std::clamp(kind, 0, 3));
      const Army& army = war_.spawn(owner, uk, x, y);
      control_.projectArmy(owner, army.x, army.y, 0.35f);
      return "army " + std::to_string(army.id);
    }
    if (verb == "move") {
      u64 id = 0; int x = 0, y = 0; in >> id >> x >> y;
      return war_.moveTo(id, Vec2i{x, y}, world_) ? "moving" : "move failed";
    }
    if (verb == "build") {
      int x = 0, y = 0; in >> x >> y;
      Tile* tile = world_.tileAt(x, y);
      if (tile == nullptr) return "build: out of bounds";
      tile->infrastructure |= 1u;
      tile->control = std::max(tile->control, 0.5f);
      return "built at " + std::to_string(x) + "," + std::to_string(y);
    }
    if (verb == "save") {
      std::string path; in >> path;
      if (path.empty()) path = "terraforge_save.txt";
      return SaveGame::save(path, world_, settlements_, politics_, control_, war_,
                            tick_, sunPhase_)
                 ? "saved " + path : std::string("save failed: ") + SaveGame::lastError();
    }
    if (verb == "load") {
      std::string path; in >> path;
      if (path.empty()) path = "terraforge_save.txt";
      return SaveGame::load(path, world_, settlements_, politics_, control_, war_,
                            tick_, sunPhase_)
                 ? "loaded " + path : std::string("load failed: ") + SaveGame::lastError();
    }
    if (verb == "new") {
      unsigned seed = 0; int w = 0, h = 0;
      in >> seed >> w >> h;
      *this = GodGame(GodGameOptions{seed, w > 0 ? w : 256, h > 0 ? h : 256,
                                     options_.kingdoms, options_.settlementsPerKingdom,
                                     options_.armiesPerKingdom});
      return "new world";
    }
    return "unknown command: " + verb;
  }

  Framebuffer render(const ViewOptions& view) const {
    Framebuffer native = view.mode25d ? TileRenderer().renderIso(world_, view)
                                      : TileRenderer().render(world_, view);
    if (!view.mode25d) {
      BorderRenderer::draw(native, control_, colours_, view.time, 1.f);
    }
    const int scale = std::max(1, renderScale_);
    Framebuffer out(native.width() * scale, native.height() * scale);
    out.clear(0xFF000000u);
    for (int y = 0; y < out.height(); ++y) {
      for (int x = 0; x < out.width(); ++x) {
        const int sx = std::min(native.width() - 1, x / scale);
        const int sy = std::min(native.height() - 1, y / scale);
        out.set(x, y, native.pixels()[static_cast<std::size_t>(sy) * native.width() + sx]);
      }
    }
    std::ostringstream hud;
    hud << "TF T" << tick_ << " K" << politics_.kingdoms().size()
        << " S" << settlements_.settlements().size()
        << " A" << war_.armies().size();
    BitmapFont::drawText(out, 3, 3, hud.str(), 0xFFFFFFFFu, 2);
    return out;
  }

  void setRenderScale(int scale) { renderScale_ = std::clamp(scale, 1, 8); }

  std::string report() const {
    std::ostringstream out;
    out << "TerraForge vertical slice\n"
        << "  seed " << options_.seed << " tick " << tick_ << " sun " << round2(sunPhase_) << "\n"
        << "  world " << world_.width() << "x" << world_.height()
        << " chunks " << world_.chunkCount() << "\n"
        << "  settlements " << settlements_.settlements().size()
        << " routes " << settlements_.routes().size()
        << " armies " << war_.armies().size() << "\n";
    for (const Kingdom& k : politics_.kingdoms()) {
      const f32 sat = politics_.satisfaction(k.id, 0, true);
      out << "  K" << k.id << " " << k.name << " leg " << round2(k.legitimacy)
          << " tre " << round2(k.treasury) << " peas " << round2(sat)
          << (k.inRebellion ? " REBEL" : "") << "\n";
    }
    return out.str();
  }

 private:
  static f32 round2(f32 v) { return std::round(v * 100.f) / 100.f; }

  Kingdom* mutableKingdom(u64 id) {
    for (Kingdom& k : politics_.kingdoms()) if (k.id == id) return &k;
    return nullptr;
  }

  void initialise() {
    const int count = std::max(1, options_.kingdoms);
    for (int k = 0; k < count; ++k) {
      const Government gov = static_cast<Government>(k % 4);
      politics_.spawnKingdom("Realm " + std::to_string(k + 1), gov, 0);
    }
    for (u64 k = 1; k <= static_cast<u64>(count); ++k) {
      Ideology ide;
      ide.authoritarian = ((k * 7) % 5 - 2) * 0.35f;
      ide.militarist = ((k * 3) % 5 - 2) * 0.35f;
      ide.traditionalist = ((k * 11) % 5 - 2) * 0.35f;
      Family& family = politics_.spawnFamily(k, "House " + std::to_string(k), ide,
                                             60.f + 10.f * float(k), 55.f + 5.f * float(k));
      if (Kingdom* kingdom = mutableKingdom(k)) kingdom->rulerFamily = family.id;
      Family& general = politics_.spawnFamily(
          k, "General " + std::to_string(k), ide, 30.f, 40.f);
      politics_.assignOffice(k, general.id, "general");
    }

    std::vector<Vec2i> used;
    for (int k = 1; k <= count; ++k) {
      for (int n = 0; n < options_.settlementsPerKingdom; ++n) {
        Vec2i spot = findSite(k, n, used);
        if (spot.x < 0) continue;
        used.push_back(spot);
        Settlement& s = settlements_.spawn(world_, float(spot.x) + 0.5f,
                                            float(spot.y) + 0.5f, k,
                                            80.f + 12.f * float(k + n));
        s.sanitation = 0.55f + 0.04f * float(n);
        control_.radiate(k, s.x, s.y, 0.9f, 14.f);
      }
    }
    for (std::size_t i = 1; i < settlements_.settlements().size(); ++i) {
      settlements_.link(settlements_.settlements()[0].id,
                        settlements_.settlements()[i].id);
    }
    for (int k = 1; k <= count; ++k) {
      for (int n = 0; n < options_.armiesPerKingdom; ++n) {
        const Settlement* s = firstSettlementOf(k);
        if (s == nullptr) break;
        war_.spawn(k, static_cast<UnitKind>(n % 4), s->x + float(n), s->y);
      }
    }
    refreshOwnership(true);
  }

  const Settlement* firstSettlementOf(int owner) const {
    for (const Settlement& s : settlements_.settlements()) {
      if (s.owner == owner && s.alive) return &s;
    }
    return nullptr;
  }

  Vec2i findSite(int kingdom, int slot, const std::vector<Vec2i>& used) const {
    const int step = std::max(8, std::min(world_.width(), world_.height()) / 12);
    for (int y = step; y < world_.height() - step; y += step) {
      for (int x = step; x < world_.width() - step; x += step) {
        const Tile* tile = world_.tileAt(x, y);
        if (tile == nullptr || tile->elevation < 0.24f || tile->elevation > 0.75f) continue;
        const int grass = int(tile->weights[static_cast<std::size_t>(Biome::Grass)] * 100.f);
        if (grass < 18) continue;
        bool occupied = false;
        for (const Vec2i& u : used) {
          if (std::abs(u.x - x) < step && std::abs(u.y - y) < step) { occupied = true; break; }
        }
        if (occupied) continue;
        const u32 h = hash3(u32(x / step), u32(y / step),
                            options_.seed ^ (u32(kingdom) * 0x9E3779B9u));
        if ((h % 4u) != u32(kingdom % 4)) continue;
        if ((h >> 8) % 8u != u32(slot % 8)) continue;
        return Vec2i{x, y};
      }
    }
    return Vec2i{-1, -1};
  }

  static u32 hash3(u32 a, u32 b, u32 c) {
    u32 h = a * 0x9E3779B9u ^ b * 0x85EBCA6Bu ^ c * 0xC2B2AE35u;
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; return h;
  }

  f32 taxRateFor(int owner) const {
    const Kingdom* k = politics_.kingdom(static_cast<u64>(owner));
    return k != nullptr ? k->taxRate : 0.1f;
  }

  std::unordered_map<u64, KingdomMetrics> metrics() const {
    std::unordered_map<u64, KingdomMetrics> out;
    for (const Kingdom& k : politics_.kingdoms()) {
      KingdomMetrics m;
      m.taxBurden = k.taxRate;
      const Family* ruler = politics_.family(k.rulerFamily);
      m.heirStrength = ruler != nullptr ? std::clamp(ruler->prestige / 100.f, 0.f, 1.f) : 0.3f;
      m.corruption = 0.1f + 0.3f * (1.f - k.legitimacy);
      int n = 0;
      f32 food = 0.f, wealth = 0.f, sanity = 0.f;
      for (const Settlement& s : settlements_.settlements()) {
        if (s.owner != int(k.id) || !s.alive) continue;
        ++n;
        food += s.food / std::max(1.f, s.pop);
        wealth += s.wealth;
        sanity += s.sanitation;
      }
      if (n > 0) {
        m.foodSecurity = std::clamp(food / float(n), 0.f, 1.f);
        m.culturalCohesion = std::clamp(sanity / float(n), 0.f, 1.f);
        m.victories = wealth / float(n) / 1000.f;
      }
      for (const auto& pair : politics_.diplomacy().allRelations()) {
        const Relations& rel = pair.second;
        if (!rel.atWar) continue;
        m.warExhaustion = std::min(1.f, m.warExhaustion + 0.25f);
      }
      out[k.id] = m;
    }
    return out;
  }

  void advanceOneTick() {
    ++tick_;
    sunPhase_ = std::fmod(sunPhase_ + 0.00005f * float(speed_), 1.f);
    scheduler_.update(CameraFocus{cameraX_, cameraY_});

    for (const Settlement& s : settlements_.settlements()) {
      if (!s.alive) continue;
      const int cx = int(s.x) / CHUNK_SIZE;
      const int cy = int(s.y) / CHUNK_SIZE;
      if (scheduler_.shouldTick(cx, cy, tick_)) settlements_.tick(world_, 0.05f, taxRateFor(s.owner));
    }
    war_.tick(0.05f, world_, control_);
    if (tick_ % 20 == 0) {
      politics_.tick(1.f, metrics());
      for (const Settlement& s : settlements_.settlements()) {
        if (s.alive) control_.radiate(s.owner, s.x, s.y, 0.7f, 12.f);
      }
      refreshOwnership(false);
    }
  }

  void refreshOwnership(bool all) {
    const int w = world_.width(), h = world_.height();
    for (int cy = 0; cy < world_.chunkRows(); ++cy) {
      for (int cx = 0; cx < world_.chunkCols(); ++cx) {
        if (!all && !scheduler_.shouldTick(cx, cy, tick_)) continue;
        for (int ly = 0; ly < CHUNK_SIZE; ++ly) {
          for (int lx = 0; lx < CHUNK_SIZE; ++lx) {
            const int x = cx * CHUNK_SIZE + lx;
            const int y = cy * CHUNK_SIZE + ly;
            if (x >= w || y >= h) break;
            Tile* tile = world_.tileAt(x, y);
            if (tile == nullptr) continue;
            f32 best = 0.f;
            const int owner = control_.dominant(x + y * w, &best);
            (void)best;
            if (owner >= 0) {
              tile->owner = owner;
              tile->control = control_.get(owner, x + y * w);
            }
          }
        }
      }
    }
  }

  GodGameOptions options_;
  World world_;
  FactionSystem politics_;
  SettlementSim settlements_;
  WarSim war_;
  ControlField control_;
  SimScheduler scheduler_;
  std::vector<u32> colours_;
  int tick_ = 0;
  int speed_ = 1;
  int renderScale_ = 2;
  bool paused_ = false;
  bool mode25d_ = false;
  f32 sunPhase_ = 0.35f;
  f32 cameraX_ = 0.f, cameraY_ = 0.f;
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_GODGAME_HPP
