#!/bin/sh
# =============================================================================
#  build-termux.sh - بناء اللعبة على أندرويد داخل Termux
#  الاستخدام من داخل مجلد المستودع:
#      sh tools/build-termux.sh
# =============================================================================
set -eu

cd "$(dirname "$0")/.."

if ! command -v pkg >/dev/null 2>&1; then
    echo "هذا السكربت يعمل داخل Termux على أندرويد فقط." >&2
    echo "ثبّت Termux من F-Droid، ثم شغّل: pkg install -y git clang make" >&2
    exit 1
fi

echo "تثبيت الأدوات (إن لم تكن موجودة)..."
pkg install -y clang make >/dev/null

echo "بناء اللعبة ومولّد العوالم..."
make -j2 game worldgen

echo
echo "✓ جاهز. شغّل اللعبة:"
echo "    ./build/game --seed 42"
echo "واكتب help داخلها لعرض الأوامر."
