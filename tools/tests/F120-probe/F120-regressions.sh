#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F120}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F120}
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/F120
MIN=10.15
TESTS=$ROOT/tools/tests

mkdir -p "$OUT" "$OBJDIR/sdk" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
[ -x "$TC/usr/bin/clang" ] || { echo "F120-regressions: SKIP toolchain missing" >&2; exit 2; }
[ -d "$LANE_SDK" ] || cp -cR "$BASE_SDK" "$LANE_SDK"

lock_acquire() {
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -ge "$_deadline" ] && { echo "F120-regressions: buildlock busy" >&2; return 1; }
        sleep 5
    done
    printf 'F120 %s regressions build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

lock_acquire
for spec in \
    "F84-probe:F84-imageprobe.m:f84-imageprobe:f84-imageprobe.host.txt:F84-gate" \
    "F92-probe:F92-imageprobe.m:f92-imageprobe:f92-imageprobe.host.txt:F92-gate" \
    "F96-probe:F96-imageprobe.m:f96-imageprobe:f96-imageprobe.host.txt:F96-gate" \
    "F101-probe:F101-imageprobe.m:f101-imageprobe:F101-imageprobe.host.txt:F101-gate" \
    "F104-probe:F104-constprobe.m:f104-constprobe:f104-constprobe.host.txt:F104-gate" \
    "F110-probe:F110-imageprobe.m:f110-imageprobe:f110-imageprobe.host.txt:F110-gate" \
    "F117-probe:F117-imageprobe.m:f117-imageprobe:F117-imageprobe.host.txt:F117-gate"; do
    d=${spec%%:*}; rest=${spec#*:}
    src=${rest%%:*}; rest=${rest#*:}
    bin=${rest%%:*}; rest=${rest#*:}
    gold=${rest%%:*}; gate=${rest#*:}
    echo "F120-regressions: $d -> $bin"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$LANE_SDK" \
        -I"$ROOT/Frameworks" -I"$LANE_SDK/usr/include" -I"$TESTS/F84-probe" -I"$TESTS/$d" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/$bin" "$TESTS/$d/$src" \
        -framework ImageIO -framework CoreGraphics -framework CoreFoundation -framework Foundation -lobjc -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/$bin"
    cp "$TESTS/$d/golden/$gold" "$SYSROOT/usr/local/share/${bin}-golden.txt"
    chmod 644 "$SYSROOT/usr/local/share/${bin}-golden.txt"
    cp "$TESTS/$d/$gate" "$SYSROOT/usr/local/bin/$gate"
    chmod 755 "$SYSROOT/usr/local/bin/$gate"
done
lock_release
trap - EXIT INT TERM
echo "F120-regressions: artifacts"
cd "$SYSROOT" && shasum -a 256 usr/local/bin/f84-imageprobe usr/local/bin/F84-gate usr/local/bin/f92-imageprobe usr/local/bin/F92-gate usr/local/bin/f96-imageprobe usr/local/bin/F96-gate usr/local/bin/f101-imageprobe usr/local/bin/F101-gate usr/local/bin/f104-constprobe usr/local/bin/F104-gate usr/local/bin/f110-imageprobe usr/local/bin/F110-gate usr/local/bin/f117-imageprobe usr/local/bin/F117-gate usr/local/share/f84-imageprobe-golden.txt usr/local/share/f92-imageprobe-golden.txt usr/local/share/f96-imageprobe-golden.txt usr/local/share/f101-imageprobe-golden.txt usr/local/share/f104-constprobe-golden.txt usr/local/share/f110-imageprobe-golden.txt usr/local/share/f117-imageprobe-golden.txt
echo "F120-regressions: PASS"
