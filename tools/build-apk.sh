#!/bin/sh
# =============================================================================
#  build-apk.sh - بناء APK قابل للتثبيت من JEOLOTX على أندرويد (ARM64)
#  لا يحتاج Gradle ولا Termux ولا طرفية على الهاتف.
#  الاستخدام من أي بيئة فيها JDK + Android SDK/NDK:
#      sh tools/build-apk.sh
# =============================================================================
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK=${ANDROID_SDK_ROOT:-/data/data/com.foxdebug.acode/cache/opencode/android-sdk}
NDK=$(ls -d "$SDK"/ndk/* 2>/dev/null | head -1)
BT=${ANDROID_BUILD_TOOLS:-$SDK/build-tools/34.0.0}
SYS="$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot"
RES="$NDK/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/18"
LINKLIB=${ANDROID_LINKLIB:-/data/data/com.foxdebug.acode/cache/opencode/android-linklib}
JAR="$SDK/platforms/android-34/android.jar"
API=21
OUT="$ROOT/build/apk"
DIST="$ROOT/dist"
APK="$DIST/Age-of-Trade-Winds-arm64-v8a.apk"

mkdir -p "$OUT/jni/arm64-v8a" "$OUT/classes" "$OUT/dex" "$OUT/gen" "$DIST"
rm -f "$OUT/AndroidManifest.xml" "$OUT/resources.arsc" "$OUT/resources.ap_"

echo "+ بناء مكتبة JNI (ARM64, Android $API)..."
clang++ -std=c++17 -O2 -fPIC -shared --target=aarch64-linux-android$API \
    --sysroot="$SYS" -resource-dir="$RES" \
    -I"$ROOT/src" -I"$ROOT/src/core" -I"$ROOT/src/game" \
    -I"$ROOT/src/world" -I"$ROOT/src/render" -I"$ROOT/src/ui" \
    -I"$SYS/usr/include/c++/v1" -I"$SYS/usr/include/aarch64-linux-android" \
    -nostdinc++ -fuse-ld=lld -L"$SYS/usr/lib/aarch64-linux-android/$API" \
    -L"$LINKLIB" \
    "$ROOT/apps/jni_bridge.cpp" -o "$OUT/jni/arm64-v8a/libjeolotx.so" \
    -lc++ -lm -ldl -llog
cp "$SYS/usr/lib/aarch64-linux-android/libc++_shared.so" "$OUT/jni/arm64-v8a/"

echo "+ بناء مكتبة JNI (ARM32, Android $API)..."
mkdir -p "$OUT/jni/armeabi-v7a"
clang++ -std=c++17 -O2 -fPIC -shared --target=armv7a-linux-androideabi$API \
    --sysroot="$SYS" -resource-dir="$RES" \
    -I"$ROOT/src" -I"$ROOT/src/core" -I"$ROOT/src/game" \
    -I"$ROOT/src/world" -I"$ROOT/src/render" -I"$ROOT/src/ui" \
    -I"$SYS/usr/include/c++/v1" -I"$SYS/usr/include/arm-linux-androideabi" \
    -nostdinc++ -fuse-ld=lld -L"$SYS/usr/lib/arm-linux-androideabi/$API" \
    -L"$LINKLIB" \
    "$ROOT/apps/jni_bridge.cpp" -o "$OUT/jni/armeabi-v7a/libjeolotx.so" \
    -lc++ -lm -ldl -llog
cp "$SYS/usr/lib/arm-linux-androideabi/libc++_shared.so" "$OUT/jni/armeabi-v7a/"

echo "+ ترجمة Java..."
CLASSES=$(find "$ROOT/android/app/src/main/java" -name '*.java')
javac -encoding UTF-8 -source 17 -target 17 -classpath "$JAR" \
    -d "$OUT/classes" $CLASSES

echo "+ تحويل إلى dex..."
java -cp "$BT/lib/d8.jar" com.android.tools.r8.D8 \
    --lib "$JAR" --min-api $API --output "$OUT/dex" \
    $(find "$OUT/classes" -name '*.class')

echo "+ إنشاء AndroidManifest.xml..."
AAPT2=${AAPT2:-$(command -v aapt2 || true)}
if [ -n "$AAPT2" ] && LD_LIBRARY_PATH=${AAPT2_LIBS:-${LD_LIBRARY_PATH:-}} "$AAPT2" version >/dev/null 2>&1; then
    echo "  (باستخدام aapt2)"
    LD_LIBRARY_PATH=${AAPT2_LIBS:-${LD_LIBRARY_PATH:-}} "$AAPT2" link -o "$OUT/resources.ap_" -I "$JAR" \
        --manifest "$ROOT/android/app/src/main/AndroidManifest.xml" \
        --java "$OUT/gen" --min-sdk-version $API --target-sdk-version 34
    python3 - "$OUT/resources.ap_" "$OUT" <<'PY'
import sys, zipfile, os
z = zipfile.ZipFile(sys.argv[1])
for n in ('AndroidManifest.xml', 'resources.arsc'):
    if n in z.namelist():
        open(os.path.join(sys.argv[2], n), 'wb').write(z.read(n))
PY
else
    echo "  (aapt2 غير متاح؛ توليد AXML مباشر)"
    python3 "$ROOT/tools/make_axml.py" "$OUT/AndroidManifest.xml"
fi

echo "+ تجميع APK..."
EXTRA=""
if [ -f "$OUT/resources.arsc" ]; then
    EXTRA="resources.arsc=$OUT/resources.arsc"
fi
python3 "$ROOT/tools/package_apk.py" "$OUT/unsigned.apk" \
    "$OUT/AndroidManifest.xml" "$OUT/dex/classes.dex" "$OUT/jni" $EXTRA

echo "+ توقيع APK..."
KS=${ANDROID_DEBUG_KEYSTORE:-/public/.android/debug.keystore}
"$BT/apksigner" sign --ks "$KS" --ks-key-alias androiddebugkey \
    --ks-pass pass:android --key-pass pass:android \
    --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true \
    --out "$APK" "$OUT/unsigned.apk"

echo "+ تحقّق..."
"$BT/apksigner" verify --verbose "$APK" | head -8
sha256sum "$APK"
ls -lh "$APK"
echo "✓ جاهز: $APK"
