#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F62}
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F62-offscreen
OUT=$ROOT/../../out/F62
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$OUT/guest" "$SRC/golden"

echo "F62-probes: host build"
clang -O2 -w -o "$OUT/host/f62-probe" "$SRC/F62-probe.c" -framework IOSurface -framework CoreGraphics -framework CoreFoundation

echo "F62-probes: host golden x2"
"$OUT/host/f62-probe" > "$OUT/host/run1.txt" 2>/dev/null
"$OUT/host/f62-probe" > "$OUT/host/run2.txt" 2>/dev/null
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
grep '^F62' "$OUT/host/run1.txt" > "$SRC/golden/f62-probe.host.txt"
echo "F62-probes: golden checks $(wc -l < "$SRC/golden/f62-probe.host.txt")"

echo "F62-probes: host diff (Eden IOSurface.m linked on host; cross-process group x excluded)"
clang -O2 -w -o "$OUT/host/f62-probe-ours" -x objective-c "$SRC/F62-probe.c" "$ROOT/Frameworks/IOSurface/IOSurface.m" \
    -I"$ROOT/Frameworks" -framework CoreGraphics -framework CoreFoundation -framework IOKit -framework Foundation -lobjc
"$OUT/host/f62-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F62' "$OUT/host-ours.txt" | grep -v '^F62 x' > "$OUT/host-ours.f62.txt" || true
grep '^F62' "$SRC/golden/f62-probe.host.txt" | grep -v '^F62 x' > "$OUT/host-golden.nox.txt"
if diff -u "$OUT/host-golden.nox.txt" "$OUT/host-ours.f62.txt" > "$OUT/host-ours.diff"; then
    echo "F62-probes: host diff CLEAN"
else
    echo "F62-probes: host diff (see $OUT/host-ours.diff)"
    grep -E '^[+-]F62' "$OUT/host-ours.diff" || true
fi

[ -d "$SDK" ] || { echo "F62-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F62-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F62-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F62 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F62-probes: guest build into $SYSROOT/usr/local"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f62-probe" -x objective-c "$SRC/F62-probe.c" \
    -framework IOSurface -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f62-probe"
cp "$SRC/golden/f62-probe.host.txt" "$SYSROOT/usr/local/share/f62-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f62-golden.txt"
cp "$SRC/F62-gate" "$SYSROOT/usr/local/bin/F62-gate"
chmod 755 "$SYSROOT/usr/local/bin/F62-gate"
cp "$SYSROOT/usr/local/bin/f62-probe" "$OUT/guest/"
lock_release
trap - EXIT INT TERM
echo "F62-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f62-probe" "$SYSROOT/usr/local/share/f62-golden.txt" "$SYSROOT/usr/local/bin/F62-gate"
echo "F62-probes: PASS"
