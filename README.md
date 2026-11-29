# JEOLOTX ENGINE

محرك محاكاة استراتيجية/اقتصادية **مكتوب بلغة C++17**، يعمل كـ **مكتبة هيدر فقط (header-only)** مع تطبيق سطر أوامر لتوليد العوالم ومحاكاتها ورسمها.

> بُني هذا المستودع على **الجزء الذي رفعته** ("Age of Great Trade") دون حذف أي شيء منه: الملفات الأصلية محفوظة كما هي في [`original/`](original/README.md)، وقد أُضيفت حولها الطبقات الناقصة والإضافات الجديدة.

---

## لمحة سريعة

```bash
make            # يبني build/worldgen و build/smoke
make test       # اختبار تكامل سريع
make demo       # يولّد build/demo.png + build/demo.json
./build/worldgen --help
```

مثال مخصص:

```bash
./build/worldgen \
  --seed 1836 --width 640 --height 320 \
  --provinces 260 --sea 90 --countries 14 \
  --years 5 --out build/demo.png --json build/demo.json
```

الناتج: صورة PNG للخريطة (تضاريس + أنهار + حدود + تلوين الدول + العواصم)، وتقرير عربي في الطرفية، وملخص JSON.

---

## ما كان موجوداً في الرفع الأصلي

| الملف الأصلي | المسار الجديد | الوصف |
|---|---|---|
| `بيانات/text.txt` | `src/core/world.hpp` | نموذج البيانات: أقاليم، ولايات، دول، أسواق، طرق، حروب |
| `توليد الخرائط/text.txt` | `src/world/mapgen.hpp` | توليد التضاريس والمناخ والأنهار والأقاليم والولايات والموارد |
| `سياسة/text.txt` | `src/game/data_politics.hpp` | شجرة السياسات، القوانين، أنظمة الحكم، الأيديولوجيا |
| `منطق السياسة/text.txt` | `src/game/politics.hpp` | تمرير القوانين، البحث، الجماعات، تعديلات الملكيات |
| `الاقتصاد (غير مكتمل)/text.txt` | `src/game/economy.hpp` | الأسواق، الأسعار، التجارة، المباني، الاستثمار، المالية |

## ما أُضيف لإكمال المحرك

| الملف | الإضافة |
|---|---|
| `src/core/types.hpp` | أنواع أساسية، `Rng`/`Noise`/`Grid`، `Date`، `Mods`، ثوابت `MK_*` |
| `src/core/arabic.hpp` | أرقام وتواريخ ونسب عربية للواجهات |
| `src/game/data_economy.hpp` | 40 سلعة، 5 احتياجات، 9 جماعات، 8 مهن، 46 مبنى، 36 تقنية |
| `src/game/data_culture.hpp` | ثقافات وأديان وأسماء خيالية للحكام والأماكن والدول |
| `src/game/init.hpp` | تهيئة العالم: ثقافات، دول، سكان، أسواق، علاقات، أعلام |
| `src/game/diplomacy.hpp` | تحالفات، حروب، سلام، تطور العلاقات |
| `src/game/colonization.hpp` | أقاليم أصلية، بدء/إكمال الاستعمار، الاضطرابات |
| `src/game/ai.hpp` | قرارات دورية للدول غير اللاعب |
| `src/game/simulation.hpp` | حلقة الزمن: يوم/شهر/سنة وربط كل الأنظمة |
| `src/render/png.hpp` | كاتب PNG مستقل (زليب بكتل غير مضغوطة) |
| `src/render/map_render.hpp` | رسم الخريطة إلى صورة PNG |
| `src/render/report.hpp` | تقارير نصية عربية |
| `src/jeolotx.hpp` | ترويسة شاملة تجمع كل الأنظمة |
| `apps/worldgen.cpp` | أداة CLI لتوليد/محاكاة/تصدير العالم |
| `tests/smoke.cpp` | اختبار تكامل من طرف إلى طرف |

---

## البناء

### Makefile (الأبسط)

```bash
make            # كل شيء
make worldgen   # أداة التوليد فقط
make smoke      # الاختبار فقط
make test       # تشغيل الاختبار
make demo       # مثال جاهز
make clean
```

### CMake

```bash
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake -j
ctest --test-dir build-cmake --output-on-failure
```

المكتبة `INTERFACE`، أي أن استخدامها يتم بإضافة مسارات التضمين و`#include "jeolotx.hpp"`.

### متطلبات

- مترجم C++17 (`g++` / `clang++`)
- `make` أو `cmake` (اختياري)
- **لا توجد اعتماديات خارجية**؛ PNG وكل الأنظمة مكتوبة داخل المستودع.

> ملاحظة: ملفات المحرك الأصلية تستخدم تضمينات قصيرة مثل `#include "world.hpp"`؛ لذلك أُضيفت مسارات التضمين `-Isrc/core -Isrc/game -Isrc/world -Isrc/render -Isrc/ui` بدلاً من تعديل أسطر التضمين الأصلية.

---

## خيارات أداة `worldgen`

| الخيار | الافتراضي | المعنى |
|---|---:|---|
| `--seed N` | `777` | بذرة التوليد (نفس البذرة = نفس العالم) |
| `--width N` | `512` | عرض الخريطة |
| `--height N` | `256` | ارتفاع الخريطة |
| `--provinces N` | `700` | عدد الأقاليم البرية |
| `--sea N` | `220` | عدد الأقاليم البحرية |
| `--countries N` | `22` | عدد الدول |
| `--years N` | `0` | سنوات محاكاة إضافية |
| `--months N` | `0` | أشهر محاكاة إضافية |
| `--out FILE` | `world.png` | مسار صورة الخريطة |
| `--json FILE` | — | ملخص JSON |
| `--no-map` | — | تخطي رسم الخريطة |
| `--quiet` | — | تخطي التقدم والتقرير |

---

## استخدام المحرك من الكود

```cpp
#include "jeolotx.hpp"

using namespace gs;

int main() {
    World w;
    w.set.seed = 1836;
    w.set.width = 640;
    w.set.height = 320;
    w.set.landProvinces = 260;
    w.set.seaProvinces = 90;
    w.set.countries = 14;

    initWorld(w);                  // خريطة + دول + سكان + أسواق + سياسة
    w.player = 0;

    Simulator sim(w);
    sim.runYears(5);               // حلقة الزمن الكاملة

    saveMapPng(w, "world.png");
    std::cout << worldReport(w) << countryTable(w) << newsReport(w);
}
```

يمكن استدعاء الأنظمة الفرعية مباشرة أيضاً: `pol::enactLaw`، `pol::startResearch`، `eco::queueBuilding`، `dip::declareWar`، `col::startColony`، `ai::tickAI`، إلخ. انظر [`docs/API.md`](docs/API.md).

---

## التوثيق

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — بنية المحرك وتدفق البيانات
- [`docs/API.md`](docs/API.md) — أهم الدوال مع أمثلة
- [`docs/GAMEPLAY.md`](docs/GAMEPLAY.md) — ما الذي يحاكيه المحرك فعلياً
- [`original/README.md`](original/README.md) — خريطة الملفات الأصلية

---

## حالة المشروع

يعمل المحرك فعلياً: تم توليد عالم بـ 402 إقليم، 43 ولاية، 14 دولة، ومحاكاته 5 سنوات مع إخراج PNG وJSON. اختبار `make test` ناجح.

المحتوى هنا **خيالي بالكامل** (أسماء دول وثقافات وأديان متخيلة) ولا يمثل كيانات أو مواقف حقيقية.
