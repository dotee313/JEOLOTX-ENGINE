# نسخة أندرويد (APK)

التطبيق المرفق في [الإصدار v0.3.0](https://github.com/dotee313/JEOLOTX-ENGINE/releases/tag/v0.3.0) هو **APK قابل للتثبيت مباشرة**، لا يحتاج Termux ولا طرفية.

## التثبيت

1. حمّل `Age-of-Trade-Winds-arm64-v8a.apk` على الهاتف.
2. افتح الملف واسمح بالتثبيت من مصادر غير معروفة (لمرة واحدة).
3. افتح التطبيق «Age of Trade Winds» من قائمة التطبيقات.

المتطلبات: أندرويد 7.0 (API 24) أو أحدث، ومعمارية **ARM64** (أغلب الهواتف الحديثة).

## الواجهة

- أعلى الشاشة: اسم اللعبة.
- الوسط: سجل النتائج (قابل للتمرير).
- شريط أفقي بأزرار جاهزة: `help`، `status`، `me`، `states`، `next 1`، `next 12`، `laws`، `tree`، `techs`، `buildlist`، `market`، `news`، `relations`، `wars`، `map`، `save`، `load`، ومسح الشاشة.
- الأسفل: حقل لكتابة أي أمر من أوامر [`GAME.md`](GAME.md) وزر «تشغيل».

الحفظ والخريطة يُكتبان داخل مجلد بيانات التطبيق (`/data/data/com.jeolotx/files`)، لذلك لا حاجة لصلاحيات تخزين خارجية.

## البناء من المصدر

```sh
sh tools/build-apk.sh
```

السكربت يبني `libjeolotx.so` عبر NDK (من `android-sdk` الموجود في بيئة ACODE)، ويترجم Java إلى dex، ويولّد `AndroidManifest.xml` الثنائي (عبر `tools/make_axml.py` إذا لم يتوفر aapt2)، ثم يوقّع APK بمفتاح تصحيح أندرويد. الناتج في `dist/`.

## ملاحظات

- اللعبة تعمل على **نفس المحرك** (`src/jeolotx_session.hpp`) الذي تستخدمه نسخة الطرفية؛ الجسر `apps/jni_bridge.cpp` ينقل الأوامر فقط.
- لا يتطلب APK صلاحيات INTERNET أو STORAGE.
- إذا ظهر خطأ «التطبيق لا يعمل» على جهاز غير ARM64، استخدم نسخة Termux من المصدر.
