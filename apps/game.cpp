// =============================================================================
//  game.cpp  -  نسخة الطرفية من Age of Trade Winds
//  منطق اللعة كامل في jeolotx_session.hpp ويُشارك مع نسخة أندرويد (JNI).
// =============================================================================
#include "jeolotx_session.hpp"
#include <cstdlib>
#include <unistd.h>

// ----------------------------------------------------------------------------
//  نقطة الدخول
// ----------------------------------------------------------------------------
int main(int argc, char** argv) {
    GenSettings set;
    set.seed = 1836;
    set.width = 384;
    set.height = 192;
    set.landProvinces = 300;
    set.seaProvinces = 100;
    set.countries = 12;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto val = [&]() -> std::string { return (i + 1 < argc) ? argv[++i] : std::string(); };
        if (a == "--seed") set.seed = (u64)std::strtoull(val().c_str(), nullptr, 10);
        else if (a == "--width") set.width = std::atoi(val().c_str());
        else if (a == "--height") set.height = std::atoi(val().c_str());
        else if (a == "--countries") set.countries = std::atoi(val().c_str());
        else if (a == "--help") { std::cout << "الاستخدام: game [--seed N] [--width N] [--height N] [--countries N]\n"; return 0; }
        else { std::cerr << "خيار غير معروف: " << a << "\n"; return 2; }
    }

    Game g;
    g.w.set = set;
    std::cout << "╔══════════════════════════════════════════════════════════════╗\n"
              << "║  " << kTitle << "  —  " << kTitleAr << "                       ║\n"
              << "╚══════════════════════════════════════════════════════════════╝\n";
    std::cout << "جارٍ توليد العالم (البذرة " << set.seed << ")...\n";
    initWorld(g.w);
    g.player = 0;
    std::cout << "✓ جاهز. أنت " << pc(g).name << " [" << pc(g).tag << "]. اكتب help لعرض الأوامر.\n";

    bool interactive = isatty(STDIN_FILENO) != 0;
    std::string line;
    while (true) {
        if (interactive) std::cout << "\njeolotx> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        if (tokens(line).empty()) continue;
        if (tokens(line)[0] == "quit" || tokens(line)[0] == "exit") {
            std::cout << "وداعاً.\n";
            break;
        }
        runCommand(g, line, true);
    }
    return 0;
}
