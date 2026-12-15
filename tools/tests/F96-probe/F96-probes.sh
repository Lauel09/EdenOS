#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F96}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/out/arm64-obj-F96/sdk/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F96-probe
OUT=$ROOT/out/F96
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F96-probes: host build"
clang -O1 -fblocks -o "$OUT/host/bin/f96-imageprobe" "$SRC/F96-imageprobe.m" -I"$ROOT/tools/tests/F84-probe" -framework ImageIO -framework CoreGraphics -framework CoreFoundation -framework Foundation

echo "F96-probes: host golden x2"
"$OUT/host/bin/f96-imageprobe" > "$OUT/host-run1.txt"
"$OUT/host/bin/f96-imageprobe" > "$OUT/host-run2.txt"
diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt"
grep '^F96 ' "$OUT/host-run1.txt" > "$SRC/golden/f96-imageprobe.host.txt"
echo "golden checks: $(wc -l < "$SRC/golden/f96-imageprobe.host.txt")"

[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
[ -d "$SDK" ] || { echo "F96-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F96-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F96-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F96 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F96-probes: guest build into $SYSROOT/usr/local/bin (SDK $SDK)"
lock_acquire
"$TOOLS/clang" -arch arm64 -O1 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" -I"$SRC" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f96-imageprobe" "$SRC/F96-imageprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -framework Foundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f96-imageprobe"
cp "$SRC/golden/f96-imageprobe.host.txt" "$SYSROOT/usr/local/share/f96-imageprobe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f96-imageprobe-golden.txt"
cp "$SYSROOT/usr/local/bin/f96-imageprobe" "$OUT/guest-bin/"
cp "$SRC/F96-gate" "$SYSROOT/usr/local/bin/F96-gate"
chmod 755 "$SYSROOT/usr/local/bin/F96-gate"
lock_release
trap - EXIT INT TERM
echo "F96-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f96-imageprobe" "$SYSROOT/usr/local/share/f96-imageprobe-golden.txt" "$SYSROOT/usr/local/bin/F96-gate"
echo "F96-probes: PASS"
