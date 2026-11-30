# JEOLOTX ENGINE

<div align="center">
  <img src="assets/logo.png" alt="JEOLOTX logo" width="220">
  <img src="assets/logo-alt.png" alt="JEOLOTX alternate artwork" width="220">
  <h2>Age of Trade Winds</h2>
  <p><b>عصر الرياح التجارية</b> — لعبة استراتيجية تفاعلية مبنية على المحرك</p>
</div>

محرك محاكاة استراتيجية/اقتصادية **مكتوب بلغة C++17**، يعمل كـ **مكتبة هيدر فقط (header-only)** مع تطبيقين: مولّد عالم، ولعبة تفاعلية.

> بُني هذا المستودع على **الجزء الذي رفعته** ("Age of Great Trade") دون حذف أي شيء منه: الملفات الأصلية محفوظة كما هي في [`original/`](original/README.md)، وقد أُضيفت حولها الطبقات الناقصة والإضافات الجديدة.

> GitHub لا يوفر «شعار مستودع» مستقل، لذلك وُضعت الصور التي أرفقتها في [`assets/`](assets/) وظهرت في أعلى هذه الصفحة كلogo للمشروع وللعبة.

---

## لمحة سريعة

```bash
make            # يبني worldgen + game + smoke
make test       # اختبار تكامل سريع
make demo       # يولّد build/demo.png + build/demo.json
make play       # يبدأ اللعبة التفاعلية
./build/worldgen --help
./build/game --help
```

### على أندرويد (APK جاهز، بدون طرفية)

حمّل [`Age-of-Trade-Winds-v0.4.0.apk`](https://github.com/dotee313/JEOLOTX-ENGINE/releases/download/v0.4.0/Age-of-Trade-Winds-v0.4.0.apk) من [الإصدار v0.4.0](https://github.com/dotee313/JEOLOTX-ENGINE/releases/tag/v0.4.0)، ثم افتحه على هاتفك وثبّته. التطبيق فيه **خريطة 2D تفاعلية** (سحب، تكبير بإصبعين، نقر على إقليم لعرض معلوماته) مع أزرار وحقل أوامر، ولا يحتاج Termux. يعمل على **أندرويد 5.0+** ويحتوي مكتبات **ARM64 وARM32**. المستودع عام، لذا يعمل رابط التحميل مباشرة.

إن أردت البناء من المصدر على هاتفك (اختياري):

```sh
pkg update -y && pkg install -y git clang make
git clone https://github.com/dotee313/JEOLOTX-ENGINE.git
cd JEOLOTX-ENGINE
sh tools/build-termux.sh
./build/game --seed 42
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

## اللعبة: Age of Trade Winds

```bash
make play
# أو: ./build/game --seed 42 --width 384 --height 192 --countries 12
```

اللعبة طرفية تفاعلية تعمل على **نفس المحرك** (لا نسخة منفصلة من المنطق). تتحكم في دولة واحدة وتستطيع:

- تمرير القوانين، بحث عقد شجرة السياسات والتقنيات، تغيير النظام.
- ضبط الضرائب والرسوم والإنفاق العسكري والتعليم.
- طلب بناء المباني في ولاياتك حسب الربحية والموارد.
- التحالف، إعلان الحرب، عقد السلام، واستعمار الأراضي الأصلية.
- تقدّم الزمن شهراً بشهر مع تحديث الأسواق والتجارة والأخبار.
- عرض خريطة ASCII في الطرفية أو تصدير خريطة PNG.
- **الحفظ والتحميل** بأمان: يُسجَّل البذرة + الإعدادات + قراراتك، ويُعاد تشغيلها عند التحميل للحصول على حالة مطابقة تماماً.

اكتب `help` داخل اللعبة لقائمة الأوامر. التفاصيل في [`docs/GAME.md`](docs/GAME.md).

### أسماء مقترحة للعبة (كلها تبدأ بـ Age of ...)

| الاسم | المعنى |
|---|---|
| **Age of Trade Winds** ⭐ | عصر الرياح التجارية — الاسم المستخدم حالياً |
| Age of Caravans | عصر القوافل |
| Age of Silk Roads | عصر طرق الحرير |
| Age of Merchant Kings | عصر ملوك التجار |
| Age of Sails & Spices | عصر الأشرعة والتوابل |
| Age of Crowns & Commerce | عصر التيجان والتجارة |
| Age of Foundries | عصر المصاهر |
| Age of Horizons | عصر الآفاق |

يمكن تغيير العنوان المعروض بتعديل `kTitle`/`kTitleAr` في `apps/game.cpp`.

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
| `apps/game.cpp` | اللعبة التفاعلية (أوامر + حفظ/تحميل + خرائط) |
| `src/jeolotx_session.hpp` | منطق اللعبة المشترك بين الطرفية وأندرويد |
| `apps/jni_bridge.cpp` + `android/` | واجهة أندرويد (JNI + واجهة مستخدم داخل APK) |
| `tools/build-apk.sh` | بناء APK من المصدر |
| `assets/` | شعار اللعبة/المشروع (الصور التي أرفقتها) |
| `tests/smoke.cpp` | اختبار تكامل من طرف إلى طرف |

---

## البناء

### Makefile (الأبسط)

```bash
make            # كل شيء
make worldgen   # أداة التوليد فقط
make game       # اللعبة فقط
make smoke      # الاختبار فقط
make test       # تشغيل الاختبار
make demo       # مثال جاهز
make play       # تشغيل اللعبة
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
- [`docs/GAME.md`](docs/GAME.md) — دليل لعب «Age of Trade Winds»
- [`docs/ANDROID.md`](docs/ANDROID.md) — تثبيت APK وبناؤه من المصدر
- [`original/README.md`](original/README.md) — خريطة الملفات الأصلية

---

## مسار محرك TerraForge

أُضيف مسار مستقل جديد داخل المستودع تحت [`terraforge/`](terraforge/README.md): محرك محاكاة **C++20** للعبة god-sim ثنائية/2.5D، مع CMake presets وCI على لينكس/ويندوز/ماك وسجل قرارات معمارية (ADRs). اكتملت المراحل M0–M6، بما فيها التضاريس المتآكلة والأنهار، الإضاءة والجسيمات، السكان والتجارة، السياسة والثورات، الحدود والحروب، والحفظ/التحميل ووضع اللعب القابل للتشغيل. هذا المسار **لا يغيّر** لعبة `Age of Trade Winds` ولا نظام بنائها؛ لكل مسار إصداره وتاريخه الخاصان.

```bash
cd terraforge
cmake --preset tf-headless
cmake --build --preset tf-headless --parallel 4
ctest --preset tf-headless --output-on-failure   # 10/10
cmake --build --preset tf-headless --target tf_m0_preview tf_m1_preview tf_m2_preview tf_m6_preview
./build/tf-headless/tf_god_sim --headless --width 128 --height 128 --scale 2 --seed 1337
```

التفاصيل والمراحل في [`terraforge/MILESTONE.md`](terraforge/MILESTONE.md) و[`terraforge/docs/adr/`](terraforge/docs/adr/README.md).

---

## حالة المشروع

يعمل المحرك فعلياً: تم توليد عالم بـ 402 إقليم، 43 ولاية، 14 دولة، ومحاكاته 5 سنوات مع إخراج PNG وJSON. اختبار `make test` ناجح، واللعبة التفاعلية تعمل مع حفظ/تحميل مطابق للحالة.

المحتوى هنا **خيالي بالكامل** (أسماء دول وثقافات وأديان متخيلة) ولا يمثل كيانات أو مواقف حقيقية.
