// TerraForge Milestone 6: playable vertical slice. Headless scripted mode is
// deterministic for CI; optional X11 mode presents the same GodGame state.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include "terraforge/render/Framebuffer.hpp"
#include "terraforge/render/SoftwareRHI.hpp"
#include "terraforge/sim/GodGame.hpp"

#ifdef TF_ENABLE_X11
#include "terraforge/render/X11Window.hpp"
#endif

namespace {

struct Options {
  unsigned seed = 1337;
  int width = 256;
  int height = 256;
  int scale = 2;
  int ticks = 0;
  int speed = 1;
  int kingdoms = 4;
  tf::f32 time = 0.35f;
  std::string out = "terraforge_slice.png";
  std::string report = "terraforge_slice_report.txt";
  std::string script;
  std::string save;
  bool headless = false;
  bool mode25d = false;
  bool particles = false;
};

void usage() {
  std::cout << "Usage: tf_god_sim [options]\n"
            << "  --seed N        world seed (default 1337)\n"
            << "  --width N       world width in tiles (default 256)\n"
            << "  --height N      world height in tiles (default 256)\n"
            << "  --scale N       pixels per tile (default 2)\n"
            << "  --kingdoms N    number of realms (default 4)\n"
            << "  --speed N       ticks per step (1..16)\n"
            << "  --ticks N       deterministic headless ticks (default 0)\n"
            << "  --time F        initial sun phase 0..1\n"
            << "  --script FILE   replay one command per line\n"
            << "  --commands TEXT semicolon-separated commands\n"
            << "  --save FILE     load this save before replay\n"
            << "  --out FILE      PNG snapshot (default terraforge_slice.png)\n"
            << "  --report FILE   text report (default terraforge_slice_report.txt)\n"
            << "  --25d           isometric presentation\n"
            << "  --particles     show HUD particles in 2.5D\n"
            << "  --headless      no X11 window\n";
}

template <class T>
bool parseValue(const std::string& text, T& out) {
  if (text.empty()) return false;
  try {
    std::size_t used = 0;
    if constexpr (std::is_unsigned_v<T>) {
      const unsigned long long v = std::stoull(text, &used, 10);
      if (used != text.size()) return false;
      out = static_cast<T>(v);
    } else if constexpr (std::is_floating_point_v<T>) {
      const double v = std::stod(text, &used);
      if (used != text.size()) return false;
      out = static_cast<T>(v);
    } else {
      const long long v = std::stoll(text, &used, 10);
      if (used != text.size()) return false;
      out = static_cast<T>(v);
    }
    return true;
  } catch (...) {
    return false;
  }
}

bool parseOptions(int argc, char** argv, Options& opt) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      usage();
      return false;
    }
    auto take = [&](const char* flag, std::string& value) {
      const std::string prefix = std::string(flag) + "=";
      if (arg.rfind(prefix, 0) == 0) {
        value = arg.substr(prefix.size());
        return true;
      }
      if (arg == flag) {
        if (i + 1 >= argc) return false;
        value = argv[++i];
        return true;
      }
      return false;
    };
    std::string v;
    if (arg == "--headless") { opt.headless = true; continue; }
    if (arg == "--25d") { opt.mode25d = true; continue; }
    if (arg == "--particles") { opt.particles = true; continue; }
    if (take("--seed", v)) { if (!parseValue(v, opt.seed)) return false; continue; }
    if (take("--width", v)) { if (!parseValue(v, opt.width)) return false; continue; }
    if (take("--height", v)) { if (!parseValue(v, opt.height)) return false; continue; }
    if (take("--scale", v)) { if (!parseValue(v, opt.scale)) return false; continue; }
    if (take("--kingdoms", v)) { if (!parseValue(v, opt.kingdoms)) return false; continue; }
    if (take("--speed", v)) { if (!parseValue(v, opt.speed)) return false; continue; }
    if (take("--ticks", v)) { if (!parseValue(v, opt.ticks)) return false; continue; }
    if (take("--time", v)) { if (!parseValue(v, opt.time)) return false; continue; }
    if (take("--out", v)) { opt.out = v; continue; }
    if (take("--report", v)) { opt.report = v; continue; }
    if (take("--script", v)) { opt.script = v; continue; }
    if (take("--commands", v)) { opt.script = v; continue; }
    if (take("--save", v)) { opt.save = v; continue; }
    std::cerr << "Unknown option: " << arg << "\n";
    return false;
  }
  return true;
}

std::vector<std::string> splitCommands(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream stream(text);
  std::string line;
  while (std::getline(stream, line)) {
    for (char& c : line) if (c == ';') c = '\n';
    std::istringstream pieces(line);
    std::string piece;
    while (std::getline(pieces, piece)) {
      const std::size_t first = piece.find_first_not_of(" \t\r\n");
      if (first == std::string::npos) continue;
      if (piece[first] == '#') continue;
      lines.push_back(piece.substr(first));
    }
  }
  return lines;
}

std::vector<std::string> loadCommands(const Options& opt) {
  if (opt.script.empty()) return {};
  std::ifstream file(opt.script);
  if (file.good()) {
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return splitCommands(buffer.str());
  }
  // A literal command string is accepted when the path does not exist.
  return splitCommands(opt.script);
}

void writeText(const std::string& path, const std::string& text) {
  if (path.empty()) return;
  std::ofstream file(path, std::ios::binary);
  if (file.good()) file << text;
}

std::string defaultScript() {
  return "status\n"
         "speed 2\n"
         "step 200\n"
         "war 1 2\n"
         "step 200\n"
         "peace 1 2\n"
         "revolution 3\n"
         "step 200\n"
         "status\n";
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parseOptions(argc, argv, opt)) return 1;

  tf::GodGameOptions gameOpt;
  gameOpt.seed = opt.seed;
  gameOpt.width = opt.width;
  gameOpt.height = opt.height;
  gameOpt.kingdoms = std::max(1, opt.kingdoms);
  tf::GodGame game(gameOpt);
  game.setRenderScale(std::clamp(opt.scale, 1, 8));
  game.command("speed " + std::to_string(std::clamp(opt.speed, 1, 16)));
  game.command("time " + std::to_string(opt.time));
  if (!opt.save.empty()) {
    std::cout << game.command("load " + opt.save) << "\n";
  }

  // A scripted replay is deterministic; CI uses the default demo list.
  const std::vector<std::string> commands = !opt.script.empty()
      ? loadCommands(opt)
      : (opt.headless && opt.ticks <= 0 ? splitCommands(defaultScript())
                                        : std::vector<std::string>());
  if (!commands.empty()) {
    for (const std::string& line : commands) {
      std::istringstream in(line);
      std::string verb;
      in >> verb;
      if (verb == "step") {
        int count = 1;
        in >> count;
        game.step(std::clamp(count, 0, 100000));
        std::cout << "step -> tick " << game.tick() << "\n";
      } else {
        std::cout << line << " -> " << game.command(line) << "\n";
      }
    }
  } else if (opt.ticks > 0) {
    game.step(opt.ticks);
    std::cout << "advanced " << opt.ticks << " steps -> tick " << game.tick() << "\n";
  }

  tf::ViewOptions view;
  view.time = game.sunPhase();
  view.mode25d = opt.mode25d;
  view.particles = opt.particles || opt.mode25d;
  view.grid = false;
  view.rivers = true;
  view.shading = true;
  view.postFx = true;
  tf::Framebuffer frame = game.render(view);
  tf::SoftwareRHI software;
  software.present(frame);

  const std::string report = game.report();
  std::cout << report;
  if (!opt.out.empty() && !frame.writePng(opt.out)) {
    std::cerr << "Failed to write PNG: " << opt.out << "\n";
    return 2;
  }
  if (!opt.out.empty()) std::cout << "png: " << opt.out << "\n";
  writeText(opt.report, report);

  if (opt.headless) return 0;

#ifdef TF_ENABLE_X11
  tf::X11Window window;
  if (!window.open(frame.width(), frame.height(), "TerraForge M6 vertical slice")) {
    std::cerr << "X11 unavailable; use --headless\n";
    return 3;
  }
  tf::IRHI* rhi = &window;
  int lastTick = game.tick();
  while (!window.shouldClose()) {
    int key = 0;
    while (window.popKey(&key)) {
      switch (key) {
        case ' ': game.command(game.paused() ? "resume" : "pause"); break;
        case '+': case '=': game.command("speed " + std::to_string(std::min(16, game.speed() + 1))); break;
        case '-': game.command("speed " + std::to_string(std::max(1, game.speed() - 1))); break;
        case 'w': game.command("war 1 2"); break;
        case 'p': game.command("peace 1 2"); break;
        case 'r': game.command("revolution 3"); break;
        case 'v': game.command(game.mode25d() ? "mode 2d" : "mode 25d"); break;
        case 's': game.command("save terraforge_save.txt"); break;
        case 'l': game.command("load terraforge_save.txt"); break;
        case 'i': std::cout << game.command("inspect 128 128") << "\n"; break;
        case 65361: game.setCamera(game.cameraX() - 4.f, game.cameraY()); break;  // left
        case 65363: game.setCamera(game.cameraX() + 4.f, game.cameraY()); break;  // right
        case 65362: game.setCamera(game.cameraX(), game.cameraY() - 4.f); break;  // up
        case 65364: game.setCamera(game.cameraX(), game.cameraY() + 4.f); break;  // down
        case 'q': window.close(); break;
        default: break;
      }
    }
    if (!game.paused()) game.step();
    if (game.tick() != lastTick) {
      lastTick = game.tick();
      view.time = game.sunPhase();
      view.mode25d = game.mode25d();
      view.particles = opt.particles || view.mode25d;
      frame = game.render(view);
    }
    rhi->present(frame);
    window.pollEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
#else
  std::cerr << "Built without X11; use --headless\n";
  return 3;
#endif
  return 0;
}
