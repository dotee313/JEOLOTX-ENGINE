# دليل API

كل الأنظمة في مساحة الاسم `gs`. أدرج `#include "jeolotx.hpp"`، أو أدرج الترويسات المطلوبة بشكل فردي.

## التهيئة

```cpp
gs::World w;
w.set.seed = 1234;
w.set.width = 512;  w.set.height = 256;
w.set.landProvinces = 700;  w.set.seaProvinces = 220;
w.set.countries = 22;
gs::initWorld(w, [](float p, const char* task){ /* progress */ });
```

| الدالة | الملف | الوصف |
|---|---|---|
| `initWorld(World&, Progress)` | `init.hpp` | التهيئة الكاملة (خريطة + كل الأنظمة) |
| `MapGen(w).run(prog)` | `mapgen.hpp` | توليد الخريطة فقط |
| `initCultures / initCountries / initMarkets / initPopulation / initPolitics` | `init.hpp` | خطوات التهيئة الفردية |

## الزمن

```cpp
gs::Simulator sim(w);
sim.advanceDay();       // يوم واحد (يحترم w.paused و w.speed)
sim.advanceMonth();     // دورة شهرية كاملة
sim.runMonths(12);
sim.runYears(3);
```

`Simulator(World&, Log)` يقبل callable للرسائل الشهرية.

## الاقتصاد (`namespace gs::eco`)

| الدالة | الوصف |
|---|---|
| `initMarketPrices(Market&)` | تهيئة أسعار السلع |
| `rebuildMarketMembership(World&)` | ربط الولايات بالأسواق |
| `seedWorldEconomy(World&)` | مباني ورؤوس أموال أولية |
| `tickEconomyMonthly(World&)` | دورة الاقتصاد الشهرية |
| `addPop(State&, culture, religion, prof, size, native)` | إضافة فئة سكانية |
| `recomputeStatePop(State&)` / `recomputeAllStatePop(World&)` | إعادة حساب الإجماليات |
| `buildCost(World&, State&, defId)` | تكلفة مستوى مبنى |
| `queueBuilding(World&, State&, defId, owner, double* budget)` | إضافة للطابور (يخصم من الميزانية) |
| `tickConstruction(World&, State&)` | تقدم البناء |
| `bestBuildingFor(World&, State&, Market&, double* profit)` | أنسب مبنى حسب الربح |
| `privateInvestment / foreignInvestment / tickCountryFinance` | الاستثمار والمالية |
| `executeTrade / autoTrade / marketsConnected` | التجارة بين الأسواق |

الجداول: `kGoods[]`, `kFood[]`, `kNeeds[]`, `kProfs[]`, `buildings()`, `techs()`, `FOOD_PER_K`.

## السياسة (`namespace gs::pol`)

```cpp
if (!gs::pol::lawBlockReason(c, LG_TRADE, 2)) gs::pol::enactLaw(w, c, LG_TRADE, 2);
if (!gs::pol::nodeBlockReason(c, node))       gs::pol::researchNode(w, c, node);
gs::pol::startResearch(c, techId);
gs::pol::tickPoliticsMonthly(w);
```

| الدالة | الوصف |
|---|---|
| `ensureVectors(Country&)` | تهيئة متجهات التقنيات/الشجرة/القوانين |
| `grantNode / grantTech` | منح عقدة أو تقنية مباشرة |
| `computeMods(Country&)` | تجميع تأثيرات `MK_*` |
| `updateInterestGroups(World&, Country&)` | تحديث قوة الجماعات |
| `lawBlockReason / enactLaw` | شروط/تمرير قانون |
| `nodeBlockReason / researchNode` | شروط/بحث عقدة سياسية |
| `govBlockReason / changeGovernment` | تغيير نظام الحكم |
| `techBlockReason / startResearch / bestTechToResearch` | التقنيات |
| `modsText(Mods&, maxLines)` | نص ملخص التأثيرات |

الجداول: `politicalTree()`, `lawGroups()`, `kGovs[]`, `kDefaultLaws[]`, `kIgIdeal[]`, `kIgNames[]`.

## الدبلوماسية (`namespace gs::dip`)

```cpp
gs::dip::proposeAlliance(w, 0, 1, /*type*/ 0);
gs::dip::declareWar(w, 0, 1, /*targetState*/ 12, "نزاع حدودي");
gs::dip::makePeace(w, warId, /*attackerVictory*/ true);
gs::dip::tickDiplomacyMonthly(w);
```

`allianceBlockReason` و`warBlockReason` يعيدان سبب المنع أو `nullptr`.

## الاستعمار (`namespace gs::col`)

```cpp
if (gs::col::colonizable(w, countryId, stateId))
    gs::col::startColony(w, countryId, stateId);
gs::col::tickColonizationMonthly(w);
```

## الذكاء الاصطناعي (`namespace gs::ai`)

`tickAI(World&)` يشغّل لكل دولة `tunePolicies`، `maybeResearch`، `maybeEnactLaw`، `maybeBuild`، `maybeColonize`، `maybeDiplomacy`. يمكن استدعاء أي واحدة منها فردياً.

## الرسم والتقارير

```cpp
gs::MapStyle style; style.targetWidth = 1400; style.provinceBorders = true;
gs::saveMapPng(w, "map.png", style);
gs::PngImage img = gs::renderMap(w, style);  // img.rgb, img.w, img.h

std::cout << gs::worldReport(w);
std::cout << gs::countryTable(w);
std::cout << gs::countryReport(w, 0);
std::cout << gs::marketReport(w);
std::cout << gs::newsReport(w);
```

`PngImage::set/get/dot/write` متاحة أيضاً لرسم رسوم مخصصة.

## أدوات مساعدة (`types.hpp`, `arabic.hpp`)

`clampf/clampi`, `lerp`, `smoothstep`, `Rng` (`range/irange/chance/next/shuffle`), `Noise` (`noise/fbm`), `Grid<T>`, `Color` (`blend/rgb`), `Vec2` (`dist`), `Date` (`text/shortText/nextMonth`), `M({...})` لبناء `Mods`, `ar::num/signedNum/compact/percent/dateText`.

## مثال كامل

انظر `apps/worldgen.cpp` و`tests/smoke.cpp`.
