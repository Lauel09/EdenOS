#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F48 probes: host golden (run twice, diffed) and guest builds of the F46 and
# F48 differential probes, their goldens and gates, into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F48}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$ROOT/out/F48/sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F48
F46SRC=$ROOT/tools/tests/F46
OUT=$ROOT/out/F48
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host-bin" "$SRC/golden"

echo "F48-probes: host golden"
clang -O2 -fblocks -o "$OUT/host-bin/f48-cgprobe" "$SRC/F48-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation
"$OUT/host-bin/f48-cgprobe" 2>/dev/null > "$OUT/f48-cgprobe.host.1.txt"
"$OUT/host-bin/f48-cgprobe" 2>/dev/null > "$OUT/f48-cgprobe.host.2.txt"
grep -v '^F48-CGPROBE pdf' "$OUT/f48-cgprobe.host.1.txt" > "$OUT/f48-cgprobe.host.1f.txt"
grep -v '^F48-CGPROBE pdf' "$OUT/f48-cgprobe.host.2.txt" > "$OUT/f48-cgprobe.host.2f.txt"
diff -u "$OUT/f48-cgprobe.host.1f.txt" "$OUT/f48-cgprobe.host.2f.txt"
cp "$OUT/f48-cgprobe.host.2.txt" "$SRC/golden/f48-cgprobe.host.txt"

[ -d "$SDK" ] || { echo "F48-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F48-probes: SKIP no $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F48-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; return 1; }
        sleep 5
    done
    printf 'F48 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F48-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
for pair in "F48:$SRC/f48-cgprobe.c:f48-cgprobe:F48-gate" "F46:$F46SRC/F46-cgprobe.c:f46-cgprobe:F46-gate"; do
    tag=$(echo "$pair" | cut -d: -f1)
    source=$(echo "$pair" | cut -d: -f2)
    probe=$(echo "$pair" | cut -d: -f3)
    gate=$(echo "$pair" | cut -d: -f4)
    dir=$(dirname "$source")
    "$TOOLS/clang" -arch arm64 -O2 -fblocks -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
        -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/$probe" "$source" \
        -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/$probe"
    cp "$dir/golden/$probe.host.txt" "$SYSROOT/usr/local/share/$probe.host.txt"
    cp "$dir/$gate" "$SYSROOT/usr/local/bin/$gate"
    chmod 644 "$SYSROOT/usr/local/share/$probe.host.txt"
    chmod 755 "$SYSROOT/usr/local/bin/$gate"
done
lock_release
trap - EXIT INT TERM

echo "F48-probes: artifacts"
shasum -a 256 \
    "$SYSROOT/usr/local/bin/f48-cgprobe" \
    "$SYSROOT/usr/local/share/f48-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/F48-gate" \
    "$SYSROOT/usr/local/bin/f46-cgprobe" \
    "$SYSROOT/usr/local/share/f46-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/F46-gate" \
    "$SYSROOT/usr/local/bin/f41-cgprobe" \
    "$SYSROOT/usr/local/share/f41-cgprobe.host.txt" \
    "$SYSROOT/usr/local/bin/F41-gate" \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics" \
    "$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
echo "F48-probes: PASS"
