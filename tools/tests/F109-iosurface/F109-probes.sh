#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F109}
SDK=${SDK:-$BUILD/out/arm64-obj-F109/sdk/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F109-iosurface
OUT=$ROOT/../../out/F109
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$OUT/guest" "$SRC/golden"

echo "F109-probes: host build"
clang -O2 -w -fobjc-exceptions -o "$OUT/host/f109-probe" -x objective-c "$SRC/F109-probe.c" -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc

echo "F109-probes: host golden x3"
"$OUT/host/f109-probe" > "$OUT/host/run1.txt" 2>/dev/null
"$OUT/host/f109-probe" > "$OUT/host/run2.txt" 2>/dev/null
"$OUT/host/f109-probe" > "$OUT/host/run3.txt" 2>/dev/null
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
diff -q "$OUT/host/run1.txt" "$OUT/host/run3.txt"
grep '^F109 ' "$OUT/host/run1.txt" > "$SRC/golden/f109-probe.host.txt"
echo "F109-probes: golden checks $(wc -l < "$SRC/golden/f109-probe.host.txt")"

echo "F109-probes: host diff (Eden IOSurface.m linked on host)"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/f109-probe.o" -x objective-c "$SRC/F109-probe.c"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/iosurface-ours.o" -x objective-c "$ROOT/Frameworks/IOSurface/IOSurface.m" -I"$ROOT/Frameworks"
clang -o "$OUT/host/f109-probe-ours" "$OUT/host/f109-probe.o" "$OUT/host/iosurface-ours.o" -framework CoreFoundation -framework IOKit -framework Foundation -lobjc
"$OUT/host/f109-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F109 ' "$OUT/host-ours.txt" > "$OUT/host-ours.f109.txt" || true
if diff -u "$SRC/golden/f109-probe.host.txt" "$OUT/host-ours.f109.txt" > "$OUT/host-ours.diff"; then
    echo "F109-probes: host diff CLEAN"
else
    echo "F109-probes: host diff MISMATCH (see $OUT/host-ours.diff)"
fi

[ -d "$SDK" ] || { echo "F109-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F109-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F109-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F109 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F109-probes: guest build into $SYSROOT/usr/local"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f109-probe" -x objective-c "$SRC/F109-probe.c" \
    -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f109-probe"
cp "$SRC/golden/f109-probe.host.txt" "$SYSROOT/usr/local/share/f109-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f109-golden.txt"
cp "$SRC/F109-gate" "$SYSROOT/usr/local/bin/F109-gate"
chmod 755 "$SYSROOT/usr/local/bin/F109-gate"
cp "$SYSROOT/usr/local/bin/f109-probe" "$OUT/guest/"
lock_release
trap - EXIT INT TERM
echo "F109-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f109-probe" "$SYSROOT/usr/local/share/f109-golden.txt" "$SYSROOT/usr/local/bin/F109-gate"
echo "F109-probes: PASS"
