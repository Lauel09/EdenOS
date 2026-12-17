#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
COORD=${COORD:-/Users/ariya/eden-os/coord}
BUILD=${BUILD:-/Users/ariya/eden-os/build}
OUTROOT=${OUTROOT:-/Users/ariya/eden-os/out}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F165}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F165}
OUT=${OUT:-$OUTROOT/F165}
NINJA=${NINJA:-$BUILD/ninja-arm64}
BASE_SDK=${BASE_SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
SDK=${SDK:-$OBJDIR/sdk/ravynOS-arm64.sdk}
TC=${TC:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
JOBS=${JOBS:-4}
MIN=10.15
SRC=$ROOT/tools/tests/F165-probe
FRAMEWORKS=${FRAMEWORKS:-"Onyx2D ImageIO"}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}
STEP=${1:-all}

mkdir -p "$OUT/host/bin" "$OUT/guest/bin" "$OBJDIR/sdk" "$OBJDIR/bmake-obj" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

host_compile() {
    clang -O1 -fblocks -w \
        -o "$OUT/host/bin/f165-survey" "$SRC/F165-survey.m" \
        -framework ImageIO -framework CoreGraphics -framework CoreFoundation
}

host_run() {
    "$OUT/host/bin/f165-survey" > "$OUT/host/run1.txt" 2>&1
    "$OUT/host/bin/f165-survey" > "$OUT/host/run2.txt" 2>&1
    grep -v '^F165S var ' "$OUT/host/run1.txt" > "$OUT/host/run1.gated"
    grep -v '^F165S var ' "$OUT/host/run2.txt" > "$OUT/host/run2.gated"
    diff -q "$OUT/host/run1.gated" "$OUT/host/run2.gated"
    if [ -f "$SRC/golden/F165-survey.host.txt" ]; then
        grep -v '^F165S var ' "$SRC/golden/F165-survey.host.txt" > "$OUT/host/golden.gated"
        diff -u "$OUT/host/golden.gated" "$OUT/host/run1.gated"
    else
        echo "F165: no golden yet, host output at $OUT/host/run1.txt"
    fi
}

guest_compile() {
    for fw in CoreGraphics ImageIO Onyx2D; do
        s=$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/A/$fw
        d=$SDK/System/Library/Frameworks/$fw.framework/Versions/A/$fw
        [ -f "$s" ] && [ -f "$d" ] && cp -f "$s" "$d"
    done
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
        -I"$SDK/usr/include" \
        -F"$SDK/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/f165-survey" "$SRC/F165-survey.m" \
        -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/f165-survey"
    cp "$SRC/F165-gate" "$SYSROOT/usr/local/bin/F165-gate"
    chmod 755 "$SYSROOT/usr/local/bin/F165-gate"
    if [ -f "$SRC/golden/F165-survey.host.txt" ]; then
        cp "$SRC/golden/F165-survey.host.txt" "$SYSROOT/usr/local/share/f165-survey-golden.txt"
        chmod 644 "$SYSROOT/usr/local/share/f165-survey-golden.txt"
    fi
}

lock() {
    deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "F165: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
        sleep 5
    done
    printf 'F165 %s build\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
}

case "$STEP" in
host)
    host_compile; host_run; echo "F165: host PASS"; exit 0 ;;
guest)
    guest_compile; echo "F165: guest staged"; exit 0 ;;
probe)
    host_compile; host_run
    [ -d "$BASE_SDK" ] || { echo "F165: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
    [ -d "$SDK" ] || cp -cR "$BASE_SDK" "$SDK"
    lock
    guest_compile
    rm -rf "$COORD/buildlock"
    trap - EXIT INT TERM
    echo "F165: probe staged"
    cd "$SYSROOT" && shasum -a 256 usr/local/bin/f165-survey usr/local/bin/F165-gate usr/local/share/f165-survey-golden.txt
    exit 0 ;;
esac

host_compile
host_run

[ -d "$BASE_SDK" ] || { echo "F165: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -x "$NINJA/tools/cc" ] || { echo "F165: FAIL no ninja tools at $NINJA" >&2; exit 1; }
[ -d "$SDK" ] || cp -cR "$BASE_SDK" "$SDK"

lock

for fw in $FRAMEWORKS; do
    echo "F165: $fw"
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

echo "F165: artifacts"
cd "$SYSROOT" && shasum -a 256 \
    System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D \
    System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO \
    usr/local/bin/f165-survey usr/local/bin/F165-gate \
    usr/local/share/f165-survey-golden.txt
echo "F165: PASS"
