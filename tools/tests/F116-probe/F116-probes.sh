#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F116 probes: host golden (run twice, diffed) then the guest probe and gate
# staged into the F116 sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
if [ ! -d "$BASE/build/sysroot-arm64" ]; then BASE=$(CDPATH= cd -- "$ROOT/.." && pwd -P); fi
BUILD=$BASE/build
COORD=$BASE/coord
SYSROOT=${F116_SYSROOT:-$BUILD/sysroot-F116}
SDK=${SDK:-$BUILD/out/arm64-obj-F116/sdk/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
MIN=10.15
SRC=$ROOT/tools/tests/F116-probe
OUT=$ROOT/out/F116
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT"

echo "F116-probes: host golden"
sh "$SRC/F116-host.sh"

[ -d "$SDK" ] || { echo "F116-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F116-probes: SKIP no $SYSROOT" >&2; exit 2; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F116-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F116 %s probes\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F116"

"$TOOLS/clang" -arch arm64 -O2 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/F116-ca-probe" "$SRC/F116-ca-probe.m" \
    -framework QuartzCore -framework CoreGraphics -framework CoreFoundation -framework Foundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/F116-ca-probe"

cp "$SRC/F116-gate.sh" "$SYSROOT/usr/local/bin/F116-gate"
chmod 755 "$SYSROOT/usr/local/bin/F116-gate"
cp "$SRC/golden/F116-ca.host.txt" "$SYSROOT/usr/local/share/F116/F116-ca.host.txt"
chmod 644 "$SYSROOT/usr/local/share/F116/F116-ca.host.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F116-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/F116-ca-probe" \
    "$SYSROOT/usr/local/bin/F116-gate" \
    "$SYSROOT/usr/local/share/F116/F116-ca.host.txt" \
    "$SYSROOT/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
echo "F116-probes: PASS"
