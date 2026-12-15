#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F136}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F136}
OUT=${OUT:-/Users/ariya/eden-os/out/F136}
NINJA=${NINJA:-$BUILD/ninja-arm64}
BASE_SDK=${BASE_SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
SDK=${SDK:-$OBJDIR/sdk/ravynOS-arm64.sdk}
TC=${TC:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
JOBS=${JOBS:-4}
MIN=10.15
SRC=$ROOT/tools/tests/F136-probe
FRAMEWORKS=${FRAMEWORKS:-"ImageIO"}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}
STEP=${1:-all}

mkdir -p "$OUT/host/bin" "$OBJDIR/sdk" "$OBJDIR/bmake-obj" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F136: fixtures"
python3 "$SRC/F136-gen.py" "$OUT/F136-fixtures.h"

echo "F136: host build + golden"
clang -O1 -I "$OUT" -o "$OUT/host/bin/f136-icc" "$SRC/F136-icc.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f136-icc" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/bin/f136-icc" > "$OUT/host/run2.txt" 2>&1
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
if [ -f "$SRC/golden/f136-icc-golden.txt" ]; then
    diff -u "$SRC/golden/f136-icc-golden.txt" "$OUT/host/run1.txt"
else
    echo "F136: no golden yet, host output at $OUT/host/run1.txt"
fi

[ "$STEP" = "host" ] && { echo "F136: host PASS"; exit 0; }

[ -d "$BASE_SDK" ] || { echo "F136: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -x "$NINJA/tools/cc" ] || { echo "F136: FAIL no ninja tools at $NINJA" >&2; exit 1; }
[ -d "$SDK" ] || cp -cR "$BASE_SDK" "$SDK"

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F136: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F136 %s build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

for fw in $FRAMEWORKS; do
    echo "F136: $fw"
    /opt/homebrew/bin/cmake -E env \
        MAKESYSPATH="$ROOT/BSD/share/mk" \
        CC="$NINJA/tools/cc" CXX="$NINJA/tools/cxx" TARGET_CLANG="$NINJA/tools/cc" \
        /opt/homebrew/bin/bmake -C "$ROOT" -j"$JOBS" TARGET_ARCH=arm64 \
        ROOT_BINARY_DIR="$BUILD" SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$OBJDIR/bmake-obj" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR=Frameworks FMWK_SUBDIR="$fw" Frameworks
done

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F136: guest probe"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" -I"$OUT" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f136-icc" "$SRC/F136-icc.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f136-icc"
if [ -f "$SRC/golden/f136-icc-golden.txt" ]; then
    cp "$SRC/golden/f136-icc-golden.txt" "$SYSROOT/usr/local/share/f136-icc-golden.txt"
    chmod 644 "$SYSROOT/usr/local/share/f136-icc-golden.txt"
fi
cp "$SRC/F136-gate" "$SYSROOT/usr/local/bin/F136-gate"
chmod 755 "$SYSROOT/usr/local/bin/F136-gate"

echo "F136: artifacts"
cd "$SYSROOT" && shasum -a 256 \
    System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO \
    usr/local/bin/f136-icc usr/local/share/f136-icc-golden.txt usr/local/bin/F136-gate
echo "F136: PASS"
