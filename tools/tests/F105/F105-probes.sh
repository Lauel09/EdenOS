#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F105 probes: host golden (run twice, diffed) then the F105 differential probe
# and the F70/F74 regression gates built into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F105}
SDK=${SDK:-$BUILD/out/arm64-obj-F105/sdk/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
MIN=10.15
SRC=$ROOT/tools/tests/F105
OUT=$ROOT/out/F105
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F105-probes: host golden"
clang -O2 -fblocks -o "$OUT/host-bin/f105-cgprobe" "$SRC/F105-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -framework ImageIO
"$OUT/host-bin/f105-cgprobe" 2>/dev/null > "$OUT/f105-cgprobe.host.1.txt"
"$OUT/host-bin/f105-cgprobe" 2>/dev/null > "$OUT/f105-cgprobe.host.2.txt"
diff -u "$OUT/f105-cgprobe.host.1.txt" "$OUT/f105-cgprobe.host.2.txt"
cp "$OUT/f105-cgprobe.host.2.txt" "$SRC/golden/f105-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F105-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F105-probes: SKIP no $SYSROOT" >&2; exit 2; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F105-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F105 %s probes\n' "$$" > "$COORD/buildlock/owner"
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

guest_build f70-cgprobe "$ROOT/tools/tests/F70/F70-cgprobe.c"
guest_build f74-cgprobe "$ROOT/tools/tests/F74/F74-cgprobe.c"
guest_build f81-cgprobe "$ROOT/tools/tests/F81/F81-cgprobe.c"
guest_build f86-cgprobe "$ROOT/tools/tests/F86/F86-cgprobe.c"
guest_build f105-cgprobe "$SRC/F105-cgprobe.c"
stage_gate F70-gate f70-cgprobe.host.txt F70
stage_gate F74-gate f74-cgprobe.host.txt F74
stage_gate F81-gate f81-cgprobe.host.txt F81
stage_gate F86-gate f86-cgprobe.host.txt F86
stage_gate F105-gate f105-cgprobe.host.txt F105

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "F105-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/f70-cgprobe" \
    "$SYSROOT/usr/local/bin/F70-gate" \
    "$SYSROOT/usr/local/share/f70-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f74-cgprobe" \
    "$SYSROOT/usr/local/bin/F74-gate" \
    "$SYSROOT/usr/local/share/f74-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f81-cgprobe" \
    "$SYSROOT/usr/local/bin/F81-gate" \
    "$SYSROOT/usr/local/share/f81-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f86-cgprobe" \
    "$SYSROOT/usr/local/bin/F86-gate" \
    "$SYSROOT/usr/local/share/f86-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/f105-cgprobe" \
    "$SYSROOT/usr/local/bin/F105-gate" \
    "$SYSROOT/usr/local/share/f105-cgprobe.host.txt" \
    "$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
echo "F105-probes: PASS"
