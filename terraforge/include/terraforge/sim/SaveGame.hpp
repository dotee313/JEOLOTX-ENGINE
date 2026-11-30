#ifndef TERRAFORGE_SIM_SAVEGAME_HPP
#define TERRAFORGE_SIM_SAVEGAME_HPP

// Milestone 6: versioned, atomic text save/load for the whole TerraForge
// simulation state.
//
// Format (first line is the version tag, every following line is one section):
//
//   TFV1
//   SEED <worldSeed> <width> <height> <politicsSeed> <warSeed>
//   TICK <tick>
//   SUN <sunPhase>
//   TILE <elev> <moist> <temp> <w0..w7> <terrain> <resources> <infrastructure>
//        <owner> <control> <cultural> <flow> <river> <plate>
//   SETTLEMENT <id> <x> <y> <owner> <pop> <food> <housing> <sanitation>
//              <defense> <wealth> <stock0..4> <satisfaction> <alive>
//   ROUTE <id> <a> <b> <wealth> <distance> <blocked>
//   KINGDOM <id> <name> <gov> <legitimacy> <treasury> <prestige> <rulerFamily>
//           <familyCount> <familyIds...> <taxRate> <militaryBudget> <alive>
//           <inRebellion> <vassal> <overlord> <vassalLoyalty>
//   FAMILY <id> <name> <wealth> <prestige> <auth> <mil> <trad>
//          <grievanceCount> [<text> <target> <year> <weight>]... <office>
//          <kingdom>
//   RELATION <a> <b> <trust> <fear> <respect> <atWar>
//   CONTROL <width> <height> <kingdomCount> <entryCount>     (header)
//   CONTROL <kingdom> <tileIndex> <value>                    (one per cell)
//   ARMY <id> <owner> <kind> <x> <y> <hp> <morale> <supply> <attack>
//        <speed> <goalX> <goalY> <alive>
//   END
//
// Floats are written with 9 significant digits (std::numeric_limits<f32>::
// max_digits10), which round-trips every finite float bit-for-bit. Strings are
// written as quoted tokens with backslash escaping (\\, \", \n, \r, \t), so
// names and offices may contain spaces and punctuation. Unknown keys are
// skipped on load and absent sections leave the corresponding target state
// untouched. Saves are written to <path>.tmp and renamed into place.

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "terraforge/core/Tile.hpp"
#include "terraforge/core/World.hpp"
#include "terraforge/pol/Control.hpp"
#include "terraforge/pol/Diplomacy.hpp"
#include "terraforge/pol/Faction.hpp"
#include "terraforge/pol/PoliticsSim.hpp"
#include "terraforge/sim/Army.hpp"
#include "terraforge/sim/Settlement.hpp"
#include "terraforge/sim/SettlementSim.hpp"
#include "terraforge/sim/WarSim.hpp"

namespace tf {

class SaveGame {
 public:
  static const std::string& lastError() { return errorRef(); }

 private:
  static std::string& errorRef() {
    static std::string error;
    return error;
  }

  static void clearError() { errorRef().clear(); }

  static bool fail(const std::string& message) {
    errorRef() = message;
    return false;
  }

  static void stripCarriageReturn(std::string& line) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
  }

  static void writeNumber(std::ostream& out, u8 value) {
    out << static_cast<int>(value);
  }

  template <class T>
  static void writeNumber(std::ostream& out, T value) {
    out << value;
  }

  static std::string quoted(const std::string& value) {
    std::string out = "\"";
    for (const unsigned char ch : value) {
      switch (ch) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(static_cast<char>(ch)); break;
      }
    }
    out.push_back('"');
    return out;
  }

  static bool tokenize(const std::string& line, std::vector<std::string>& out) {
    out.clear();
    std::size_t i = 0;
    while (i < line.size()) {
      while (i < line.size() &&
             std::isspace(static_cast<unsigned char>(line[i])) != 0) {
        ++i;
      }
      if (i >= line.size()) {
        break;
      }

      std::string token;
      if (line[i] == '"') {
        ++i;
        bool closed = false;
        while (i < line.size()) {
          const char ch = line[i++];
          if (ch == '"') {
            closed = true;
            break;
          }
          if (ch == '\\' && i < line.size()) {
            const char escaped = line[i++];
            switch (escaped) {
              case 'n': token.push_back('\n'); break;
              case 'r': token.push_back('\r'); break;
              case 't': token.push_back('\t'); break;
              case '"': token.push_back('"'); break;
              case '\\': token.push_back('\\'); break;
              default: token.push_back(escaped); break;
            }
          } else {
            token.push_back(ch);
          }
        }
        if (!closed) {
          return false;
        }
        if (i < line.size() &&
            std::isspace(static_cast<unsigned char>(line[i])) == 0) {
          return false;
        }
      } else {
        while (i < line.size() &&
               std::isspace(static_cast<unsigned char>(line[i])) == 0) {
          token.push_back(line[i++]);
        }
      }
      out.push_back(std::move(token));
    }
    return true;
  }

  class Cursor {
   public:
    explicit Cursor(std::vector<std::string> tokens)
        : tokens_(std::move(tokens)) {}

    std::size_t size() const { return tokens_.size(); }

    bool has(std::size_t count) const { return tokens_.size() >= count; }

    bool atEnd() const { return index_ == tokens_.size(); }

    template <class T>
    bool next(T& out) {
      if (index_ >= tokens_.size()) {
        return false;
      }
      std::istringstream in(tokens_[index_++]);
      in >> out;
      return static_cast<bool>(in) &&
             in.peek() == std::char_traits<char>::eof();
    }

    bool nextString(std::string& out) {
      if (index_ >= tokens_.size()) {
        return false;
      }
      out = tokens_[index_++];
      return true;
    }

    bool nextU8(u8& out) {
      int value = 0;
      if (!next(value) || value < 0 || value > 255) {
        return false;
      }
      out = static_cast<u8>(value);
      return true;
    }

    bool nextFloat(f32& out) {
      return next(out) && std::isfinite(out);
    }

   private:
    std::vector<std::string> tokens_;
    std::size_t index_ = 0;
  };

  struct ControlCell {
    int kingdom = 0;
    std::size_t index = 0;
    f32 value = 0.f;
  };

 public:
  static bool save(const std::string& path, const World& world,
                   const SettlementSim& settlements, const FactionSystem& politics,
                   const ControlField& control, const WarSim& war,
                   int tick, f32 sunPhase) {
    clearError();

    std::ostringstream out;
    out << std::setprecision(9);
    out << "TFV1\n";
    out << "SEED " << world.seed() << ' ' << world.width() << ' '
        << world.height() << ' ' << politics.seed() << ' ' << war.seed() << '\n';
    out << "TICK " << tick << '\n';
    out << "SUN " << sunPhase << '\n';

    for (int y = 0; y < world.height(); ++y) {
      for (int x = 0; x < world.width(); ++x) {
        const Tile* tile = world.tileAt(x, y);
        if (tile == nullptr) {
          return fail("save failed: world tile is missing");
        }
        out << "TILE";
        out << ' ' << tile->elevation << ' ' << tile->moisture << ' '
            << tile->temperature;
        for (const f32 weight : tile->weights) {
          out << ' ' << weight;
        }
        out << ' ';
        writeNumber(out, tile->terrain);
        out << ' ' << tile->resources << ' ' << tile->infrastructure
            << ' ' << tile->owner << ' ' << tile->control << ' '
            << tile->culturalInfluence << ' ' << tile->flow << ' ';
        writeNumber(out, tile->river);
        out << ' ';
        writeNumber(out, tile->plate);
        out << '\n';
      }
    }

    for (const Settlement& s : settlements.settlements()) {
      out << "SETTLEMENT " << s.id << ' ' << s.x << ' ' << s.y << ' '
          << s.owner << ' ' << s.pop << ' ' << s.food << ' ' << s.housing
          << ' ' << s.sanitation << ' ' << s.defense << ' ' << s.wealth;
      for (std::size_t i = 0; i < std::size(s.stock); ++i) {
        out << ' ' << s.stock[i];
      }
      out << ' ' << s.satisfaction << ' ' << (s.alive ? 1 : 0) << '\n';
    }

    // routes()/kingdoms() predate this header and have no const overload;
    // both loops below are strictly read-only.
    for (const TradeRoute& route : const_cast<SettlementSim&>(settlements).routes()) {
      out << "ROUTE " << route.id << ' ' << route.a << ' ' << route.b << ' '
          << route.wealth << ' ' << route.distance << ' '
          << (route.blocked ? 1 : 0) << '\n';
    }

    for (const Kingdom& kingdom : const_cast<FactionSystem&>(politics).kingdoms()) {
      out << "KINGDOM " << kingdom.id << ' ' << quoted(kingdom.name) << ' '
          << static_cast<int>(kingdom.government) << ' ' << kingdom.legitimacy
          << ' ' << kingdom.treasury << ' ' << kingdom.prestige << ' '
          << kingdom.rulerFamily << ' ' << kingdom.families.size();
      for (const u64 familyId : kingdom.families) {
        out << ' ' << familyId;
      }
      out << ' ' << kingdom.taxRate << ' ' << kingdom.militaryBudget << ' '
          << (kingdom.alive ? 1 : 0) << ' ' << (kingdom.inRebellion ? 1 : 0)
          << ' ' << (kingdom.vassal ? 1 : 0) << ' ' << kingdom.overlord << ' '
          << kingdom.vassalLoyalty << '\n';
    }

    for (const auto& entry : politics.families()) {
      const Family& family = entry.second;
      out << "FAMILY " << entry.first << ' ' << quoted(family.name) << ' '
          << family.wealth << ' ' << family.prestige << ' '
          << family.ideology.authoritarian << ' '
          << family.ideology.militarist << ' '
          << family.ideology.traditionalist << ' ' << family.grievances.size();
      for (const Grievance& grievance : family.grievances) {
        out << ' ' << quoted(grievance.text) << ' '
            << grievance.targetKingdom << ' ' << grievance.year << ' '
            << grievance.weight;
      }
      out << ' ' << quoted(family.office) << ' ' << family.kingdom << '\n';
    }

    for (const auto& entry : politics.diplomacy().allRelations()) {
      const Relations& rel = entry.second;
      out << "RELATION " << entry.first.first << ' ' << entry.first.second
          << ' ' << rel.trust << ' ' << rel.fear << ' ' << rel.respect << ' '
          << (rel.atWar ? 1 : 0) << '\n';
    }

    const int controlWidth = control.width();
    const int controlHeight = control.height();
    const int controlKingdoms = control.kingdomCount();
    const std::size_t controlTiles =
        static_cast<std::size_t>(controlWidth) *
        static_cast<std::size_t>(controlHeight);
    const std::size_t controlEntries =
        controlTiles * static_cast<std::size_t>(controlKingdoms);
    out << "CONTROL " << controlWidth << ' ' << controlHeight << ' '
        << controlKingdoms << ' ' << controlEntries << '\n';
    for (int kingdom = 0; kingdom < controlKingdoms; ++kingdom) {
      for (std::size_t index = 0; index < controlTiles; ++index) {
        out << "CONTROL " << kingdom << ' ' << index << ' '
            << control.get(kingdom, static_cast<int>(index)) << '\n';
      }
    }

    for (const Army& army : war.armies()) {
      out << "ARMY " << army.id << ' ' << army.owner << ' '
          << static_cast<int>(army.kind) << ' ' << army.x << ' ' << army.y
          << ' ' << army.hp << ' ' << army.morale << ' ' << army.supply << ' '
          << army.attack << ' ' << army.speed << ' ' << army.goal.x << ' '
          << army.goal.y << ' ' << (army.alive ? 1 : 0) << '\n';
    }

    out << "END\n";
    if (!out.good()) {
      return fail("save failed: could not build save data");
    }

    const std::string temporary = path + ".tmp";
    {
      std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
      if (!file) {
        return fail("save failed: cannot open temporary file " + temporary);
      }
      file << out.str();
      file.flush();
      if (!file.good()) {
        file.close();
        std::remove(temporary.c_str());
        return fail("save failed: could not write " + temporary);
      }
    }

    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
      // Windows cannot rename over an existing file; POSIX can.
      std::remove(path.c_str());
      if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::remove(temporary.c_str());
        return fail("save failed: cannot finalize " + path);
      }
    }
    return true;
  }

  static bool load(const std::string& path, World& world,
                   SettlementSim& settlements, FactionSystem& politics,
                   ControlField& control, WarSim& war,
                   int& tick, f32& sunPhase) {
    clearError();

    std::ifstream in(path, std::ios::binary);
    if (!in) {
      return fail("load failed: cannot open save file " + path);
    }

    std::string line;
    if (!std::getline(in, line)) {
      return fail("load failed: save file is empty");
    }
    stripCarriageReturn(line);
    if (line != "TFV1") {
      return fail("load failed: unsupported save version '" + line + "'");
    }

    // Everything is parsed into temporaries and committed only after the whole
    // file validated, so a bad or wrong-sized save leaves the target intact.
    World loadedWorld(world.width(), world.height());
    SettlementSim loadedSettlements;
    FactionSystem loadedPolitics;
    WarSim loadedWar;

    unsigned worldSeed = 1u;
    unsigned politicsSeed = politics.seed();
    unsigned warSeed = war.seed();
    bool havePoliticsSeed = false;
    bool haveWarSeed = false;
    int fileWidth = -1;
    int fileHeight = -1;
    bool haveDimensions = false;

    int loadedTick = tick;
    f32 loadedSun = sunPhase;
    bool haveTick = false;
    bool haveSun = false;

    bool haveTiles = false;
    bool haveSettlements = false;
    bool haveRoutes = false;
    bool haveKingdoms = false;
    bool haveFamilies = false;
    bool haveRelations = false;
    bool haveControl = false;
    bool haveArmies = false;
    bool haveEnd = false;

    std::size_t tileCount = 0;
    int controlWidth = -1;
    int controlHeight = -1;
    int controlKingdoms = -1;
    std::vector<ControlCell> controlCells;
    std::vector<std::pair<u64, u64>> savedRulers;

    while (std::getline(in, line)) {
      stripCarriageReturn(line);
      const auto bad = [&line](const std::string& message) {
        return fail("load failed: " + message + " (line: " + line + ")");
      };

      std::vector<std::string> tokens;
      if (!tokenize(line, tokens)) {
        return bad("malformed token");
      }
      if (tokens.empty()) {
        continue;
      }

      const std::string& key = tokens[0];
      Cursor cursor(std::vector<std::string>(tokens.begin() + 1, tokens.end()));

      if (key == "SEED") {
        if (!cursor.next(worldSeed)) {
          return bad("invalid SEED section");
        }
        if (cursor.has(2)) {
          int width = 0;
          int height = 0;
          if (!cursor.next(width) || !cursor.next(height) || width <= 0 ||
              height <= 0) {
            return bad("invalid SEED dimensions");
          }
          fileWidth = width;
          fileHeight = height;
          haveDimensions = true;
          loadedWorld = World(width, height);
        }
        if (loadedWorld.seed() != worldSeed) {
          // World exposes no seed setter; generate() establishes the seed and
          // the TILE lines below overwrite every generated tile field.
          loadedWorld.generate(worldSeed);
        }
        if (cursor.has(4)) {
          if (!cursor.next(politicsSeed)) {
            return bad("invalid politics seed");
          }
          havePoliticsSeed = true;
        }
        if (cursor.has(5)) {
          if (!cursor.next(warSeed)) {
            return bad("invalid war seed");
          }
          haveWarSeed = true;
        }
      } else if (key == "TICK") {
        if (!cursor.next(loadedTick)) {
          return bad("invalid TICK section");
        }
        haveTick = true;
      } else if (key == "SUN") {
        if (!cursor.nextFloat(loadedSun)) {
          return bad("invalid SUN section");
        }
        haveSun = true;
      } else if (key == "TILE") {
        f32 elevation = 0.f, moisture = 0.f, temperature = 0.f;
        std::array<f32, static_cast<std::size_t>(Biome::COUNT)> weights{};
        u8 terrain = 0;
        u32 resources = 0;
        u16 infrastructure = 0;
        int owner = -1;
        f32 tileControl = 0.f, cultural = 0.f, flow = 0.f;
        u8 river = 0, plate = 0;
        if (!cursor.nextFloat(elevation) || !cursor.nextFloat(moisture) ||
            !cursor.nextFloat(temperature)) {
          return bad("invalid TILE climate");
        }
        for (f32& weight : weights) {
          if (!cursor.nextFloat(weight)) {
            return bad("invalid TILE weight");
          }
        }
        if (!cursor.nextU8(terrain) || !cursor.next(resources) ||
            !cursor.next(infrastructure) || !cursor.next(owner) ||
            !cursor.nextFloat(tileControl) || !cursor.nextFloat(cultural) ||
            !cursor.nextFloat(flow) || !cursor.nextU8(river) ||
            !cursor.nextU8(plate) || !cursor.atEnd()) {
          return bad("invalid TILE fields");
        }

        const int width = loadedWorld.width();
        const int height = loadedWorld.height();
        const std::size_t expected =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        if (tileCount >= expected) {
          return bad("too many TILE entries");
        }
        const int x = static_cast<int>(tileCount % static_cast<std::size_t>(width));
        const int y = static_cast<int>(tileCount / static_cast<std::size_t>(width));
        Tile* tile = loadedWorld.tileAt(x, y);
        if (tile == nullptr) {
          return bad("TILE outside world");
        }
        tile->elevation = elevation;
        tile->moisture = moisture;
        tile->temperature = temperature;
        tile->weights = weights;
        tile->terrain = terrain;
        tile->resources = resources;
        tile->infrastructure = infrastructure;
        tile->owner = owner;
        tile->control = tileControl;
        tile->culturalInfluence = cultural;
        tile->flow = flow;
        tile->river = river;
        tile->plate = plate;
        ++tileCount;
        haveTiles = true;
      } else if (key == "SETTLEMENT") {
        Settlement s;
        int alive = 0;
        if (!cursor.next(s.id) || !cursor.nextFloat(s.x) ||
            !cursor.nextFloat(s.y) || !cursor.next(s.owner) ||
            !cursor.nextFloat(s.pop) || !cursor.nextFloat(s.food) ||
            !cursor.nextFloat(s.housing) || !cursor.nextFloat(s.sanitation) ||
            !cursor.nextFloat(s.defense) || !cursor.nextFloat(s.wealth)) {
          return bad("invalid SETTLEMENT fields");
        }
        for (f32& stock : s.stock) {
          if (!cursor.nextFloat(stock)) {
            return bad("invalid SETTLEMENT stock");
          }
        }
        if (!cursor.nextFloat(s.satisfaction) || !cursor.next(alive) ||
            !cursor.atEnd()) {
          return bad("invalid SETTLEMENT tail");
        }
        s.alive = alive != 0;
        loadedSettlements.settlements().push_back(s);
        haveSettlements = true;
      } else if (key == "ROUTE") {
        TradeRoute route;
        int blocked = 0;
        if (!cursor.next(route.id) || !cursor.next(route.a) ||
            !cursor.next(route.b) || !cursor.nextFloat(route.wealth) ||
            !cursor.nextFloat(route.distance) || !cursor.next(blocked) ||
            !cursor.atEnd()) {
          return bad("invalid ROUTE section");
        }
        route.blocked = blocked != 0;
        loadedSettlements.routes().push_back(route);
        haveRoutes = true;
      } else if (key == "KINGDOM") {
        Kingdom kingdom;
        std::size_t familyCount = 0;
        int government = 0;
        int alive = 0, rebellion = 0, vassal = 0;
        if (!cursor.next(kingdom.id) || !cursor.nextString(kingdom.name) ||
            !cursor.next(government) || !cursor.nextFloat(kingdom.legitimacy) ||
            !cursor.nextFloat(kingdom.treasury) ||
            !cursor.nextFloat(kingdom.prestige) ||
            !cursor.next(kingdom.rulerFamily) || !cursor.next(familyCount)) {
          return bad("invalid KINGDOM header");
        }
        if (government < 0 || government > 3) {
          return bad("invalid KINGDOM government");
        }
        kingdom.government = static_cast<Government>(government);
        for (std::size_t i = 0; i < familyCount; ++i) {
          u64 familyId = 0;
          if (!cursor.next(familyId)) {
            return bad("invalid KINGDOM family list");
          }
          kingdom.families.push_back(familyId);
        }
        if (!cursor.nextFloat(kingdom.taxRate) ||
            !cursor.nextFloat(kingdom.militaryBudget) || !cursor.next(alive) ||
            !cursor.next(rebellion) || !cursor.next(vassal) ||
            !cursor.next(kingdom.overlord) ||
            !cursor.nextFloat(kingdom.vassalLoyalty) || !cursor.atEnd()) {
          return bad("invalid KINGDOM tail");
        }
        kingdom.alive = alive != 0;
        kingdom.inRebellion = rebellion != 0;
        kingdom.vassal = vassal != 0;
        savedRulers.emplace_back(kingdom.id, kingdom.rulerFamily);
        loadedPolitics.kingdoms().push_back(kingdom);
        haveKingdoms = true;
      } else if (key == "FAMILY") {
        Family family;
        std::size_t grievanceCount = 0;
        if (!cursor.next(family.id) || !cursor.nextString(family.name) ||
            !cursor.nextFloat(family.wealth) ||
            !cursor.nextFloat(family.prestige) ||
            !cursor.nextFloat(family.ideology.authoritarian) ||
            !cursor.nextFloat(family.ideology.militarist) ||
            !cursor.nextFloat(family.ideology.traditionalist) ||
            !cursor.next(grievanceCount)) {
          return bad("invalid FAMILY header");
        }
        for (std::size_t i = 0; i < grievanceCount; ++i) {
          Grievance grievance;
          if (!cursor.nextString(grievance.text) ||
              !cursor.next(grievance.targetKingdom) ||
              !cursor.next(grievance.year) ||
              !cursor.nextFloat(grievance.weight)) {
            return bad("invalid FAMILY grievance");
          }
          family.grievances.push_back(std::move(grievance));
        }
        if (!cursor.nextString(family.office) || !cursor.next(family.kingdom) ||
            !cursor.atEnd()) {
          return bad("invalid FAMILY tail");
        }
        loadedPolitics.families().emplace(family.id, std::move(family));
        haveFamilies = true;
      } else if (key == "RELATION") {
        u64 a = 0, b = 0;
        Relations rel;
        int atWar = 0;
        if (!cursor.next(a) || !cursor.next(b) || !cursor.nextFloat(rel.trust) ||
            !cursor.nextFloat(rel.fear) || !cursor.nextFloat(rel.respect) ||
            !cursor.next(atWar) || !cursor.atEnd()) {
          return bad("invalid RELATION section");
        }
        rel.atWar = atWar != 0;
        loadedPolitics.diplomacy().relation(a, b) = rel;
        haveRelations = true;
      } else if (key == "CONTROL") {
        if (!haveControl) {
          if (!cursor.next(controlWidth) || !cursor.next(controlHeight) ||
              !cursor.next(controlKingdoms)) {
            return bad("invalid CONTROL header");
          }
          haveControl = true;
        } else {
          ControlCell cell;
          std::size_t count = 0;
          if (!cursor.next(cell.kingdom) || !cursor.next(count) ||
              !cursor.nextFloat(cell.value) || !cursor.atEnd()) {
            return bad("invalid CONTROL entry");
          }
          cell.index = count;
          controlCells.push_back(cell);
        }
      } else if (key == "ARMY") {
        Army army;
        int kind = 0;
        int alive = 0;
        if (!cursor.next(army.id) || !cursor.next(army.owner) ||
            !cursor.next(kind) || !cursor.nextFloat(army.x) ||
            !cursor.nextFloat(army.y) || !cursor.nextFloat(army.hp) ||
            !cursor.nextFloat(army.morale) || !cursor.nextFloat(army.supply) ||
            !cursor.nextFloat(army.attack) || !cursor.nextFloat(army.speed) ||
            !cursor.next(army.goal.x) || !cursor.next(army.goal.y) ||
            !cursor.next(alive) || !cursor.atEnd()) {
          return bad("invalid ARMY section");
        }
        if (kind < 0 || kind > 3) {
          return bad("invalid ARMY kind");
        }
        army.kind = static_cast<UnitKind>(kind);
        army.alive = alive != 0;
        loadedWar.armies().push_back(army);
        haveArmies = true;
      } else if (key == "END") {
        haveEnd = true;
      }
      // Unknown keys (including future sections such as FUTURE) are skipped.
    }

    if (!haveEnd) {
      return fail("load failed: truncated save file (missing END)");
    }

    const int expectedWidth = haveDimensions ? fileWidth : world.width();
    const int expectedHeight = haveDimensions ? fileHeight : world.height();
    if (expectedWidth <= 0 || expectedHeight <= 0) {
      return fail("load failed: invalid world dimensions");
    }
    if (haveDimensions &&
        (fileWidth != world.width() || fileHeight != world.height())) {
      return fail("load failed: world size mismatch (save " +
                  std::to_string(fileWidth) + "x" + std::to_string(fileHeight) +
                  ", target " + std::to_string(world.width()) + "x" +
                  std::to_string(world.height()) + ")");
    }

    const std::size_t expectedTiles =
        static_cast<std::size_t>(expectedWidth) *
        static_cast<std::size_t>(expectedHeight);
    if (haveTiles && tileCount != expectedTiles) {
      return fail("load failed: truncated tile data (" +
                  std::to_string(tileCount) + " of " +
                  std::to_string(expectedTiles) + " tiles)");
    }

    if (haveControl) {
      if (controlWidth != expectedWidth || controlHeight != expectedHeight) {
        return fail("load failed: control field size mismatch");
      }
      if (controlKingdoms < 0) {
        return fail("load failed: invalid control kingdom count");
      }
      const std::size_t expectedCells = expectedTiles *
          static_cast<std::size_t>(controlKingdoms);
      if (controlCells.size() != expectedCells) {
        return fail("load failed: truncated control data (" +
                    std::to_string(controlCells.size()) + " of " +
                    std::to_string(expectedCells) + " cells)");
      }
      for (const ControlCell& cell : controlCells) {
        if (cell.kingdom < 0 || cell.kingdom >= controlKingdoms ||
            cell.index >= expectedTiles) {
          return fail("load failed: control cell outside field");
        }
      }
    }

    // Commit only after every check passed. loadedWorld was constructed with
    // the saved dimensions (or the target dimensions when SEED omits them),
    // and its tiles were filled during parsing.
    if (haveTiles) {
      world = loadedWorld;
    }
    if (haveSettlements) {
      settlements.settlements() = loadedSettlements.settlements();
    }
    if (haveRoutes) {
      settlements.routes() = loadedSettlements.routes();
    }
    if (haveKingdoms) {
      politics.kingdoms() = loadedPolitics.kingdoms();
    }
    if (haveFamilies) {
      politics.families() = loadedPolitics.families();
    }
    // Kingdoms are in place before families; restore the saved ruler ids now.
    for (const auto& ruler : savedRulers) {
      for (Kingdom& kingdom : politics.kingdoms()) {
        if (kingdom.id == ruler.first) {
          kingdom.rulerFamily = ruler.second;
          break;
        }
      }
    }
    if (haveRelations) {
      politics.diplomacy().allRelations() =
          loadedPolitics.diplomacy().allRelations();
    }
    if (havePoliticsSeed) {
      politics.setSeed(politicsSeed);
    }
    if (haveControl) {
      ControlField loadedControl(loadedWorld, controlKingdoms);
      for (const ControlCell& cell : controlCells) {
        loadedControl.set(cell.kingdom, static_cast<int>(cell.index),
                          cell.value);
      }
      control = loadedControl;
    }
    if (haveArmies) {
      war.armies() = loadedWar.armies();
    }
    if (haveWarSeed) {
      war.setSeed(warSeed);
    }
    if (haveTick) {
      tick = loadedTick;
    }
    if (haveSun) {
      sunPhase = loadedSun;
    }
    (void)worldSeed;  // World carries its own seed via the committed tiles.
    return true;
  }
};

}  // namespace tf

#endif  // TERRAFORGE_SIM_SAVEGAME_HPP
