#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F67 probes: host golden (run twice, diffed) then the guest build of the
# F67 differential probe, its golden and gate, into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F67}
SDK=${SDK:-$BUILD/out/arm64-obj-F67/sdk/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
MIN=10.15
SRC=$ROOT/tools/tests/F67
OUT=$ROOT/out/F67
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F67-probes: host golden"
clang -O2 -fblocks -o "$OUT/host-bin/f67-cgprobe" "$SRC/F67-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -framework ImageIO
"$OUT/host-bin/f67-cgprobe" 2>/dev/null > "$OUT/f67-cgprobe.host.1.txt"
"$OUT/host-bin/f67-cgprobe" 2>/dev/null > "$OUT/f67-cgprobe.host.2.txt"
diff -u "$OUT/f67-cgprobe.host.1.txt" "$OUT/f67-cgprobe.host.2.txt"
cp "$OUT/f67-cgprobe.host.2.txt" "$SRC/golden/f67-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F67-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F67-probes: SKIP no $SYSROOT" >&2; exit 2; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F67-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F67 %s probes\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

echo "F67-probes: guest build into $SYSROOT/usr/local/bin"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f67-cgprobe" "$SRC/F67-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f67-cgprobe"
cp "$SRC/golden/f67-cgprobe.host.txt" "$SYSROOT/usr/local/share/f67-cgprobe.host.txt"
cp "$SRC/F67-gate" "$SYSROOT/usr/local/bin/F67-gate"
chmod 644 "$SYSROOT/usr/local/share/f67-cgprobe.host.txt"
chmod 755 "$SYSROOT/usr/local/bin/F67-gate"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F67-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/f67-cgprobe" \
    "$SYSROOT/usr/local/share/f67-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/F67-gate" \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics" \
    "$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
echo "F67-probes: PASS"
