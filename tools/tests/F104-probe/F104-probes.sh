#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F104}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/out/arm64-obj-F104/sdk/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F104-probe
OUT=$ROOT/out/F104
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F104-probes: host build"
clang -O1 -o "$OUT/host/bin/f104-constprobe" "$SRC/F104-constprobe.m" -framework ImageIO -framework CoreGraphics -framework CoreFoundation

echo "F104-probes: host golden x2"
"$OUT/host/bin/f104-constprobe" > "$OUT/host-run1.txt"
"$OUT/host/bin/f104-constprobe" > "$OUT/host-run2.txt"
diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt"
grep '^F104 ' "$OUT/host-run1.txt" > "$SRC/golden/F104-constprobe.host.txt"
echo "golden checks: $(wc -l < "$SRC/golden/F104-constprobe.host.txt")"

[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
[ -d "$SDK" ] || { echo "F104-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F104-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F104-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F104 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F104-probes: guest build into $SYSROOT/usr/local/bin (SDK $SDK)"
lock_acquire
"$TOOLS/clang" -arch arm64 -O1 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f104-constprobe" "$SRC/F104-constprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f104-constprobe"
cp "$SRC/golden/F104-constprobe.host.txt" "$SYSROOT/usr/local/share/f104-constprobe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f104-constprobe-golden.txt"
cp "$SYSROOT/usr/local/bin/f104-constprobe" "$OUT/guest-bin/"
cp "$SRC/F104-gate" "$SYSROOT/usr/local/bin/F104-gate"
chmod 755 "$SYSROOT/usr/local/bin/F104-gate"
lock_release
trap - EXIT INT TERM
echo "F104-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f104-constprobe" "$SYSROOT/usr/local/share/f104-constprobe-golden.txt" "$SYSROOT/usr/local/bin/F104-gate"
echo "F104-probes: PASS"
