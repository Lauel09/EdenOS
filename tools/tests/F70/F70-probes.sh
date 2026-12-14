#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F70 probes: host golden (run twice, diffed) then the F70 differential probe
# and the F41/F46/F48/F67 regression gates built into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F70}
SDK=${SDK:-$BUILD/out/arm64-obj-F70/sdk/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
MIN=10.15
SRC=$ROOT/tools/tests/F70
OUT=$ROOT/out/F70
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F70-probes: host golden"
clang -O2 -fblocks -o "$OUT/host-bin/f70-cgprobe" "$SRC/F70-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -framework ImageIO
"$OUT/host-bin/f70-cgprobe" 2>/dev/null > "$OUT/f70-cgprobe.host.1.txt"
"$OUT/host-bin/f70-cgprobe" 2>/dev/null > "$OUT/f70-cgprobe.host.2.txt"
diff -u "$OUT/f70-cgprobe.host.1.txt" "$OUT/f70-cgprobe.host.2.txt"
cp "$OUT/f70-cgprobe.host.2.txt" "$SRC/golden/f70-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F70-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F70-probes: SKIP no $SYSROOT" >&2; exit 2; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F70-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F70 %s probes\n' "$$" > "$COORD/buildlock/owner"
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

guest_build f41-cgprobe "$ROOT/tools/tests/F41/F41-cgprobe.c"
guest_build f46-cgprobe "$ROOT/tools/tests/F46/F46-cgprobe.c"
guest_build f48-cgprobe "$ROOT/tools/tests/F48/F48-cgprobe.c"
guest_build f67-cgprobe "$ROOT/tools/tests/F67/F67-cgprobe.c"
guest_build f70-cgprobe "$SRC/F70-cgprobe.c"
stage_gate F41-gate f41-cgprobe.host.txt F41
stage_gate F46-gate f46-cgprobe.host.txt F46
stage_gate F48-gate f48-cgprobe.host.txt F48
stage_gate F67-gate f67-cgprobe.host.txt F67
stage_gate F70-gate f70-cgprobe.host.txt F70

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F70-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/f41-cgprobe" \
    "$SYSROOT/usr/local/bin/F41-gate" \
    "$SYSROOT/usr/local/share/f41-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f46-cgprobe" \
    "$SYSROOT/usr/local/bin/F46-gate" \
    "$SYSROOT/usr/local/share/f46-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f48-cgprobe" \
    "$SYSROOT/usr/local/bin/F48-gate" \
    "$SYSROOT/usr/local/share/f48-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f67-cgprobe" \
    "$SYSROOT/usr/local/bin/F67-gate" \
    "$SYSROOT/usr/local/share/f67-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f70-cgprobe" \
    "$SYSROOT/usr/local/bin/F70-gate" \
    "$SYSROOT/usr/local/share/f70-cgprobe.host.txt" \
    "$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
echo "F70-probes: PASS"
