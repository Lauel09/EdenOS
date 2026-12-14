#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F36}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F36-offscreen
OUT=$ROOT/out/F36
CGFW="-framework CoreGraphics -framework CoreFoundation"
CTFW="-framework CoreText -framework CoreGraphics -framework CoreFoundation"
HOSTFONT=${HOSTFONT:-/System/Library/Fonts/Supplemental/Georgia.ttf}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F36-probes: host build"
clang -O2 -o "$OUT/host-bin/f36-cgprobe" "$SRC/F36-cgprobe.c" $CGFW
clang -O2 -o "$OUT/host-bin/f36-ctprobe" "$SRC/F36-ctprobe.m" $CTFW

echo "F36-probes: host golden x2"
"$OUT/host-bin/f36-cgprobe" > "$OUT/f36-cgprobe.host.1.txt"
"$OUT/host-bin/f36-cgprobe" > "$OUT/f36-cgprobe.host.2.txt"
diff -u "$OUT/f36-cgprobe.host.1.txt" "$OUT/f36-cgprobe.host.2.txt"
cp "$OUT/f36-cgprobe.host.2.txt" "$SRC/golden/f36-cgprobe.host.txt"
"$OUT/host-bin/f36-ctprobe" "$HOSTFONT" > "$OUT/f36-ctprobe.host.1.txt"
"$OUT/host-bin/f36-ctprobe" "$HOSTFONT" > "$OUT/f36-ctprobe.host.2.txt"
diff -u "$OUT/f36-ctprobe.host.1.txt" "$OUT/f36-ctprobe.host.2.txt"
cp "$OUT/f36-ctprobe.host.2.txt" "$SRC/golden/f36-ctprobe.host.txt"

[ -d "$SDK" ] || { echo "F36-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F36-probes: SKIP no $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F36-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; return 1; }
        sleep 5
    done
    printf 'F36 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F36-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f36-cgprobe" "$SRC/F36-cgprobe.c" \
    $CGFW -lobjc -lSystem
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f36-ctprobe" "$SRC/F36-ctprobe.m" \
    $CTFW -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f36-cgprobe" "$SYSROOT/usr/local/bin/f36-ctprobe"
cp "$SRC/golden/f36-cgprobe.host.txt" "$SYSROOT/usr/local/share/f36-cgprobe.host.txt"
cp "$SRC/golden/f36-ctprobe.host.txt" "$SYSROOT/usr/local/share/f36-ctprobe.host.txt"
chmod 644 "$SYSROOT/usr/local/share/f36-cgprobe.host.txt" "$SYSROOT/usr/local/share/f36-ctprobe.host.txt"
lock_release
trap - EXIT INT TERM

echo "F36-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f36-cgprobe" "$SYSROOT/usr/local/bin/f36-ctprobe" \
    "$SYSROOT/usr/local/share/f36-cgprobe.host.txt" "$SYSROOT/usr/local/share/f36-ctprobe.host.txt" \
    "$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" \
    "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText"
echo "F36-probes: PASS"
