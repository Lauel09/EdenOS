#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F41 probes: host golden (run twice, diffed) and guest build of the
# differential probe, its host golden and the gate, into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F41}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
OBJDIR=$BUILD/out/arm64-obj-F41
# Prefer the lane SDK: it carries the CoreGraphics headers this lane installs.
SDK=${SDK:-$OBJDIR/sdk/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
MIN=10.15
SRC=$ROOT/tools/tests/F41
OUT=$ROOT/out/F41
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F41-probes: host build"
clang -O2 -fblocks -o "$OUT/host-bin/f41-cgprobe" "$SRC/F41-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation

echo "F41-probes: host golden x2"
"$OUT/host-bin/f41-cgprobe" > "$OUT/f41-cgprobe.host.1.txt"
"$OUT/host-bin/f41-cgprobe" > "$OUT/f41-cgprobe.host.2.txt"
diff -u "$OUT/f41-cgprobe.host.1.txt" "$OUT/f41-cgprobe.host.2.txt"
cp "$OUT/f41-cgprobe.host.2.txt" "$SRC/golden/f41-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F41-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F41-probes: SKIP no $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F41-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; return 1; }
        sleep 5
    done
    printf 'F41 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F41-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f41-cgprobe" "$SRC/F41-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f41-cgprobe"
cp "$SRC/golden/f41-cgprobe.host.txt" "$SYSROOT/usr/local/share/f41-cgprobe.host.txt"
cp "$SRC/F41-gate" "$SYSROOT/usr/local/bin/F41-gate"
chmod 644 "$SYSROOT/usr/local/share/f41-cgprobe.host.txt"
chmod 755 "$SYSROOT/usr/local/bin/F41-gate"
lock_release
trap - EXIT INT TERM

echo "F41-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f41-cgprobe" \
    "$SYSROOT/usr/local/share/f41-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/F41-gate" \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
echo "F41-probes: PASS"
