// =============================================================================
//  worldgen.cpp  -  تطبيق سطر أوامر: يولّد عالماً، يحاكيه، ويصدر خريطة PNG
//  وتقريراً نصياً وملخص JSON اختياري.
// =============================================================================
#include "jeolotx.hpp"
#include <cstdlib>
#include <fstream>

using namespace gs;

struct Options {
    u64 seed = 777;
    int width = 512, height = 256;
    int provinces = 700, sea = 220;
    int countries = 22, years = 0, months = 0;
    std::string out = "world.png";
    std::string json;
    bool quiet = false, noMap = false;
};

static std::string argValue(int argc, char** argv, int& i) {
    if (i + 1 >= argc) {
        std::cerr << "قيمة مفقودة بعد " << argv[i] << "\n";
        std::exit(2);
    }
    return argv[++i];
}

static Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--seed") o.seed = (u64)std::strtoull(argValue(argc, argv, i).c_str(), nullptr, 10);
        else if (a == "--width") o.width = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--height") o.height = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--provinces") o.provinces = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--sea") o.sea = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--countries") o.countries = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--years") o.years = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--months") o.months = std::atoi(argValue(argc, argv, i).c_str());
        else if (a == "--out") o.out = argValue(argc, argv, i);
        else if (a == "--json") o.json = argValue(argc, argv, i);
        else if (a == "--quiet") o.quiet = true;
        else if (a == "--no-map") o.noMap = true;
        else if (a == "--help" || a == "-h") {
            std::cout << "الاستخدام: worldgen [خيارات]\n"
                      << "  --seed N       بذرة التوليد (افتراضي 777)\n"
                      << "  --width N      عرض الخريطة (128..2048)\n"
                      << "  --height N     ارتفاع الخريطة (64..1024)\n"
                      << "  --provinces N  عدد الأقاليم البرية\n"
                      << "  --sea N        عدد الأقاليم البحرية\n"
                      << "  --countries N  عدد الدول\n"
                      << "  --years N      سنوات المحاكاة\n"
                      << "  --months N     أشهر إضافية\n"
                      << "  --out FILE     مسار صورة PNG\n"
                      << "  --json FILE    ملخص JSON\n"
                      << "  --no-map       تخطي رسم الخريطة\n"
                      << "  --quiet        تخطي تقدم التوليد والتقرير\n";
            std::exit(0);
        } else {
            std::cerr << "خيار غير معروف: " << a << "\n";
            std::exit(2);
        }
    }
    return o;
}

static void writeJson(const World& w, const std::string& path) {
    std::ofstream f(path);
    if (!f) return;
    f << "{\n"
      << "  \"date\": \"" << w.date.text() << "\",\n"
      << "  \"seed\": " << w.set.seed << ",\n"
      << "  \"map\": {\"width\": " << w.W << ", \"height\": " << w.H
      << ", \"provinces\": " << w.provinces.size() << ", \"states\": " << w.states.size() << "},\n"
      << "  \"economy\": {\"globalGdp\": " << w.globalGdp << ", \"markets\": " << w.markets.size()
      << ", \"routes\": " << w.routes.size() << "},\n"
      << "  \"countries\": [\n";
    for (size_t i = 0; i < w.countries.size(); ++i) {
        const Country& c = w.countries[i];
        f << "    {\"tag\": \"" << c.tag << "\", \"name\": \"" << c.name
          << "\", \"gov\": " << c.gov << ", \"gdp\": " << c.gdp
          << ", \"pop\": " << c.popTotal << ", \"treasury\": " << c.treasury << "}"
          << (i + 1 < w.countries.size() ? "," : "") << "\n";
    }
    f << "  ]\n}\n";
}

int main(int argc, char** argv) {
    Options opt = parse(argc, argv);

    World w;
    w.set.seed = opt.seed;
    w.set.width = opt.width;
    w.set.height = opt.height;
    w.set.landProvinces = opt.provinces;
    w.set.seaProvinces = opt.sea;
    w.set.countries = opt.countries;

    MapGen::Progress progress;
    if (!opt.quiet) {
        progress = [](float f, const char* t) {
            std::cerr << "[" << (int)(f * 100.f) << "%] " << t << "\r" << std::flush;
        };
    }
    initWorld(w, progress);
    if (!opt.quiet) std::cerr << "\n";
    if (!w.countries.empty()) w.player = 0;

    Simulator sim(w);
    sim.runYears(opt.years);
    sim.runMonths(opt.months);
    w.paused = true;

    if (!opt.noMap) {
        MapStyle style;
        style.targetWidth = std::min(1400, std::max(400, opt.width));
        if (!saveMapPng(w, opt.out, style)) {
            std::cerr << "تعذّر كتابة الصورة: " << opt.out << "\n";
            return 1;
        }
    }
    if (!opt.json.empty()) writeJson(w, opt.json);

    if (!opt.quiet) {
        std::cout << worldReport(w) << "\n";
        std::cout << countryTable(w) << "\n";
        std::cout << marketReport(w) << "\n";
        std::cout << newsReport(w) << "\n";
        if (!opt.noMap) std::cout << "الخريطة: " << opt.out << "\n";
    }
    return 0;
}
