#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F20}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F20-offscreen
OUT=$ROOT/out/F20
FW="-framework CoreGraphics -framework CoreFoundation"
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden"

echo "F20-probes: host build"
clang -O2 -o "$OUT/host/bin/f20-cgprobe" "$SRC/F20-cgprobe.c" $FW

echo "F20-probes: host golden"
"$OUT/host/bin/f20-cgprobe" > "$SRC/golden/f20-cgprobe.host.txt"
clang -O2 -o "$OUT/host/bin/f20-ioprobe" "$SRC/F20-ioprobe.m" -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f20-ioprobe" > "$SRC/golden/f20-ioprobe.host.txt"
HOSTFONT=${HOSTFONT:-/System/Library/Fonts/Supplemental/Georgia.ttf}
clang -O2 -o "$OUT/host/bin/f20-ctprobe" "$SRC/F20-ctprobe.m" -framework CoreText -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f20-ctprobe" "$HOSTFONT" > "$SRC/golden/f20-ctprobe.host.txt"

[ -d "$SDK" ] || { echo "F20-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F20-probes: SKIP no $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F20-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; return 1; }
        sleep 5
    done
    printf 'F20 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F20-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f20-cgprobe" "$SRC/F20-cgprobe.c" \
    $FW -lobjc -lSystem
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f20-ioprobe" "$SRC/F20-ioprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f20-ctprobe" "$SRC/F20-ctprobe.m" \
    -framework CoreText -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f20-cgprobe" "$SYSROOT/usr/local/bin/f20-ioprobe" "$SYSROOT/usr/local/bin/f20-ctprobe"
cp "$SRC/golden/f20-cgprobe.host.txt" "$SYSROOT/usr/local/share/f20-golden.txt"
cp "$SRC/golden/f20-ioprobe.host.txt" "$SYSROOT/usr/local/share/f20-ioprobe-golden.txt"
cp "$SRC/golden/f20-ctprobe.host.txt" "$SYSROOT/usr/local/share/f20-ctprobe-golden.txt"
cp "$HOSTFONT" "$SYSROOT/usr/local/share/f20-georgia.ttf"
chmod 644 "$SYSROOT/usr/local/share/f20-golden.txt" "$SYSROOT/usr/local/share/f20-ioprobe-golden.txt" "$SYSROOT/usr/local/share/f20-ctprobe-golden.txt" "$SYSROOT/usr/local/share/f20-georgia.ttf"
cp "$SYSROOT/usr/local/bin/f20-cgprobe" "$SYSROOT/usr/local/bin/f20-ioprobe" "$SYSROOT/usr/local/bin/f20-ctprobe" "$OUT/guest-bin/"
lock_release
trap - EXIT INT TERM
echo "F20-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f20-cgprobe" "$SYSROOT/usr/local/bin/f20-ioprobe" "$SYSROOT/usr/local/bin/f20-ctprobe" "$SYSROOT/usr/local/share/f20-golden.txt" "$SYSROOT/usr/local/share/f20-ioprobe-golden.txt" "$SYSROOT/usr/local/share/f20-ctprobe-golden.txt" "$SYSROOT/usr/local/share/f20-georgia.ttf"
echo "F20-probes: PASS"
