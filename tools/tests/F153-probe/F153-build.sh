#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
OUTROOT=${OUTROOT:-$(CDPATH= cd -- "$ROOT/../../out" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F153}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F153}
OUT=${OUT:-$OUTROOT/F153}
NINJA=${NINJA:-$BUILD/ninja-arm64}
BASE_SDK=${BASE_SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
SDK=${SDK:-$OBJDIR/sdk/ravynOS-arm64.sdk}
TC=${TC:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
JOBS=${JOBS:-4}
MIN=10.15
SRC=$ROOT/tools/tests/F153-probe
FRAMEWORKS=${FRAMEWORKS:-"Onyx2D ImageIO"}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}
STEP=${1:-all}

mkdir -p "$OUT/host/bin" "$OUT/guest/bin" "$OBJDIR/sdk" "$OBJDIR/bmake-obj" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

host_compile() {
    clang -O1 -fblocks -I "$ROOT/tools/tests/F80-probe" -I "$ROOT/tools/tests/F84-probe" -I "$ROOT/Libraries/zlib" \
        -o "$OUT/host/bin/f153-survey" "$SRC/F153-survey.m" \
        -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lz
}

host_run() {
    "$OUT/host/bin/f153-survey" > "$OUT/host/run1.txt" 2>&1
    "$OUT/host/bin/f153-survey" > "$OUT/host/run2.txt" 2>&1
    grep -v '^F153S var ' "$OUT/host/run1.txt" > "$OUT/host/run1.gated"
    grep -v '^F153S var ' "$OUT/host/run2.txt" > "$OUT/host/run2.gated"
    diff -q "$OUT/host/run1.gated" "$OUT/host/run2.gated"
    if [ -f "$SRC/golden/F153-survey.host.txt" ]; then
        grep -v '^F153S var ' "$SRC/golden/F153-survey.host.txt" > "$OUT/host/golden.gated"
        diff -u "$OUT/host/golden.gated" "$OUT/host/run1.gated"
    else
        echo "F153: no golden yet, host output at $OUT/host/run1.txt"
    fi
}

guest_compile() {
    for fw in CoreGraphics ImageIO Onyx2D; do
        s=$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/A/$fw
        d=$SDK/System/Library/Frameworks/$fw.framework/Versions/A/$fw
        [ -f "$s" ] && [ -f "$d" ] && cp -f "$s" "$d"
    done
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
        -I"$ROOT/tools/tests/F80-probe" -I"$ROOT/tools/tests/F84-probe" -I"$SDK/usr/include" -I"$ROOT/Libraries/zlib" \
        -F"$SDK/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/f153-survey" "$SRC/F153-survey.m" \
        -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem -lz
    chmod 755 "$SYSROOT/usr/local/bin/f153-survey"
    cp "$SRC/F153-gate" "$SYSROOT/usr/local/bin/F153-gate"
    chmod 755 "$SYSROOT/usr/local/bin/F153-gate"
    if [ -f "$SRC/golden/F153-survey.host.txt" ]; then
        cp "$SRC/golden/F153-survey.host.txt" "$SYSROOT/usr/local/share/f153-survey-golden.txt"
        chmod 644 "$SYSROOT/usr/local/share/f153-survey-golden.txt"
    fi
}

case "$STEP" in
host)
    host_compile; host_run; echo "F153: host PASS"; exit 0 ;;
guest)
    guest_compile; echo "F153: guest staged"; exit 0 ;;
esac

host_compile
host_run

[ -d "$BASE_SDK" ] || { echo "F153: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -x "$NINJA/tools/cc" ] || { echo "F153: FAIL no ninja tools at $NINJA" >&2; exit 1; }
[ -d "$SDK" ] || cp -cR "$BASE_SDK" "$SDK"

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F153: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F153 %s build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

for fw in $FRAMEWORKS; do
    echo "F153: $fw"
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

guest_compile

echo "F153: artifacts"
cd "$SYSROOT" && shasum -a 256 \
    System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D \
    System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO \
    usr/local/bin/f153-survey usr/local/bin/F153-gate \
    $( [ -f usr/local/share/f153-survey-golden.txt ] && echo usr/local/share/f153-survey-golden.txt )
echo "F153: PASS"
