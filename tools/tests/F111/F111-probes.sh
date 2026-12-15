#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F111}
SDK=${SDK:-$BUILD/out/arm64-obj-F111/sdk/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
MIN=10.15
SRC=$ROOT/tools/tests/F111
OUT=$ROOT/out/F111
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F111-probes: host golden"
clang -O2 -fblocks -o "$OUT/host-bin/f111-cgprobe" "$SRC/F111-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation
"$OUT/host-bin/f111-cgprobe" 2>/dev/null > "$OUT/f111-cgprobe.host.1.txt"
"$OUT/host-bin/f111-cgprobe" 2>/dev/null > "$OUT/f111-cgprobe.host.2.txt"
diff -u "$OUT/f111-cgprobe.host.1.txt" "$OUT/f111-cgprobe.host.2.txt"
cp "$OUT/f111-cgprobe.host.2.txt" "$SRC/golden/f111-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F111-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F111-probes: SKIP no $SYSROOT" >&2; exit 2; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F111-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F111 %s probes\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

guest_build() {
    name=$1; src=$2
    "$TOOLS/clang" -arch arm64 -O2 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
        -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/$name" "$src" \
        -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/$name"
}

stage_gate() {
    gate=$1; golden=$2; dir=$3
    cp "$ROOT/tools/tests/$dir/$gate" "$SYSROOT/usr/local/bin/$gate"
    chmod 755 "$SYSROOT/usr/local/bin/$gate"
    cp "$ROOT/tools/tests/$dir/golden/$golden" "$SYSROOT/usr/local/share/$golden"
    chmod 644 "$SYSROOT/usr/local/share/$golden"
}

guest_build f111-cgprobe "$SRC/F111-cgprobe.c"
stage_gate F111-gate f111-cgprobe.host.txt F111

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F111-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/f111-cgprobe" \
    "$SYSROOT/usr/local/bin/F111-gate" \
    "$SYSROOT/usr/local/share/f111-cgprobe.host.txt" \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
echo "F111-probes: PASS"
