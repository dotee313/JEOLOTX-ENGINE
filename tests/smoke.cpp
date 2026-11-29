// =============================================================================
//  smoke.cpp  -  اختبار تكامل سريع: توليد عالم صغير + محاكاة + إخراج خريطة
// =============================================================================
#include "jeolotx.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace gs;

static void check(bool ok, const char* msg) {
    if (!ok) { std::cerr << "FAIL: " << msg << "\n"; std::exit(1); }
}

int main() {
    check(buildings().size() == (size_t)B_COUNT, "building table/index mismatch");
    check(techs().size() >= 28, "not enough techs");
    check(politicalTree().size() == TREE_NODES, "political tree size");
    check(lawGroups().size() == LG_COUNT, "law groups size");

    World w;
    w.set.width = 256;
    w.set.height = 128;
    w.set.landProvinces = 120;
    w.set.seaProvinces = 40;
    w.set.countries = 10;
    w.set.seed = 424242;
    initWorld(w);

    check(!w.provinces.empty(), "no provinces");
    check(w.states.size() >= 3, "too few states");
    check(w.countries.size() >= 3, "too few countries");
    check(w.markets.size() == w.countries.size(), "markets/countries mismatch");

    for (const State& s : w.states) {
        check(s.owner >= -1 && s.owner < (int)w.countries.size(), "bad state owner");
        check(s.market >= 0 && s.market < (int)w.markets.size(), "bad state market");
        check(s.popTotal > 0, "empty state population");
    }
    for (const Country& c : w.countries) {
        check(c.techDone.size() == techs().size(), "tech vector size");
        check(c.treeDone.size() == politicalTree().size(), "tree vector size");
        check(std::isfinite(c.treasury), "non-finite treasury");
    }
    size_t members = 0;
    for (const Market& m : w.markets) members += m.states.size();
    check(members == w.states.size(), "market membership mismatch");

    Simulator sim(w);
    sim.runMonths(24);
    check(w.date.year >= 1838, "clock did not advance");
    check(w.globalGdp > 0, "no global GDP");
    check(!w.routes.empty(), "no trade routes");

    PngImage img = renderMap(w, MapStyle{});
    check(img.w > 0 && img.h > 0, "empty map image");
    check(img.write("smoke_map.png"), "png write failed");

    std::cout << "OK: provinces=" << w.provinces.size() << " states=" << w.states.size()
              << " countries=" << w.countries.size() << " gdp=" << (long long)w.globalGdp
              << " routes=" << w.routes.size() << "\n";
    return 0;
}
