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
OUT="$ROOT/build/apk"
DIST="$ROOT/dist"
APK="$DIST/Age-of-Trade-Winds-arm64-v8a.apk"

mkdir -p "$OUT/jni/arm64-v8a" "$OUT/classes" "$OUT/dex" "$DIST"

echo "+ بناء مكتبة JNI (ARM64, Android 24)..."
clang++ -std=c++17 -O2 -fPIC -shared --target=aarch64-linux-android24 \
    --sysroot="$SYS" -resource-dir="$RES" \
    -I"$ROOT/src" -I"$ROOT/src/core" -I"$ROOT/src/game" \
    -I"$ROOT/src/world" -I"$ROOT/src/render" -I"$ROOT/src/ui" \
    -I"$SYS/usr/include/c++/v1" -I"$SYS/usr/include/aarch64-linux-android" \
    -nostdinc++ -fuse-ld=lld -L"$SYS/usr/lib/aarch64-linux-android/24" \
    -L"$LINKLIB" \
    "$ROOT/apps/jni_bridge.cpp" -o "$OUT/jni/arm64-v8a/libjeolotx.so" \
    -lc++ -lm -ldl -llog
cp "$SYS/usr/lib/aarch64-linux-android/libc++_shared.so" "$OUT/jni/arm64-v8a/"

echo "+ ترجمة Java..."
CLASSES=$(find "$ROOT/android/app/src/main/java" -name '*.java')
javac -encoding UTF-8 -source 17 -target 17 -classpath "$JAR" \
    -d "$OUT/classes" $CLASSES

echo "+ تحويل إلى dex..."
java -cp "$BT/lib/d8.jar" com.android.tools.r8.D8 \
    --lib "$JAR" --min-api 24 --output "$OUT/dex" \
    $(find "$OUT/classes" -name '*.class')

echo "+ إنشاء AndroidManifest.xml..."
if [ -x "$OUT/aapt2" ]; then
    "$OUT/aapt2" link -o "$OUT/resources.ap_" -I "$JAR" \
        --manifest "$ROOT/android/app/src/main/AndroidManifest.xml" \
        --java "$OUT/gen" --min-sdk-version 24 --target-sdk-version 34
    python3 - "$OUT/resources.ap_" "$OUT" <<'PY'
import sys, zipfile, os
z = zipfile.ZipFile(sys.argv[1])
for n in ('AndroidManifest.xml', 'resources.arsc'):
    if n in z.namelist():
        open(os.path.join(sys.argv[2], n), 'wb').write(z.read(n))
PY
else
    python3 "$ROOT/tools/make_axml.py" "$OUT/AndroidManifest.xml"
fi

echo "+ تجميع APK..."
python3 "$ROOT/tools/package_apk.py" "$OUT/unsigned.apk" \
    "$OUT/AndroidManifest.xml" "$OUT/dex/classes.dex" "$OUT/jni"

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
