#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F117}
OBJDIR=$BUILD/out/arm64-obj-F117
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/F117
MIN=10.15
SRC=$ROOT/tools/tests/F117-probe

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden" "$OBJDIR/tools" "$OBJDIR/sdk" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F117-probes: host build + golden x2"
clang -O1 -I "$ROOT/tools/tests/F84-probe" -o "$OUT/host/bin/f117-imageprobe" "$SRC/F117-imageprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f117-imageprobe" > "$OUT/probe-host1.txt" 2>&1
"$OUT/host/bin/f117-imageprobe" > "$OUT/probe-host2.txt" 2>&1
diff -q "$OUT/probe-host1.txt" "$OUT/probe-host2.txt"
grep '^F117 ' "$OUT/probe-host1.txt" > "$SRC/golden/F117-imageprobe.host.txt"
echo "golden checks: $(wc -l < "$SRC/golden/F117-imageprobe.host.txt")"

[ -x "$TC/usr/bin/clang" ] || { echo "F117-probes: SKIP toolchain missing" >&2; exit 2; }
[ -d "$LANE_SDK" ] || cp -cR "$BASE_SDK" "$LANE_SDK"

lock_acquire() {
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -ge "$_deadline" ] && { echo "F117-probes: buildlock busy" >&2; return 1; }
        sleep 5
    done
    printf 'F117 %s probe build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F117-probes: guest build"
lock_acquire
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$LANE_SDK" \
    -I"$ROOT/Frameworks" -I"$LANE_SDK/usr/include" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f117-imageprobe" "$SRC/F117-imageprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f117-imageprobe"
cp "$SRC/golden/F117-imageprobe.host.txt" "$SYSROOT/usr/local/share/f117-imageprobe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f117-imageprobe-golden.txt"
cp "$SRC/F117-gate" "$SYSROOT/usr/local/bin/F117-gate"
chmod 755 "$SYSROOT/usr/local/bin/F117-gate"
cp "$SYSROOT/usr/local/bin/f117-imageprobe" "$OUT/guest-bin/"
lock_release
trap - EXIT INT TERM
echo "F117-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f117-imageprobe" "$SYSROOT/usr/local/share/f117-imageprobe-golden.txt" "$SYSROOT/usr/local/bin/F117-gate"
echo "F117-probes: PASS"
