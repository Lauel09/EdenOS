#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F114}
SDK=${SDK:-$BUILD/out/arm64-obj-F114/sdk/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F114-iosurface
OUT=$ROOT/../../out/F114
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$OUT/guest" "$SRC/golden"

echo "F114-probes: host build"
clang -O2 -w -fobjc-exceptions -o "$OUT/host/f114-probe" -x objective-c "$SRC/F114-probe.c" -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc

echo "F114-probes: host golden x3"
"$OUT/host/f114-probe" > "$OUT/host/run1.txt" 2>/dev/null
"$OUT/host/f114-probe" > "$OUT/host/run2.txt" 2>/dev/null
"$OUT/host/f114-probe" > "$OUT/host/run3.txt" 2>/dev/null
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
diff -q "$OUT/host/run1.txt" "$OUT/host/run3.txt"
grep '^F114 ' "$OUT/host/run1.txt" > "$SRC/golden/f114-probe.host.txt"
echo "F114-probes: golden checks $(wc -l < "$SRC/golden/f114-probe.host.txt")"

echo "F114-probes: host diff (Eden IOSurface.m linked on host)"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/f114-probe.o" -x objective-c "$SRC/F114-probe.c"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/iosurface-ours.o" -x objective-c "$ROOT/Frameworks/IOSurface/IOSurface.m" -I"$ROOT/Frameworks"
clang -o "$OUT/host/f114-probe-ours" "$OUT/host/f114-probe.o" "$OUT/host/iosurface-ours.o" -framework CoreFoundation -framework IOKit -framework Foundation -lobjc
"$OUT/host/f114-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F114 ' "$OUT/host-ours.txt" > "$OUT/host-ours.f114.txt" || true
if diff -u "$SRC/golden/f114-probe.host.txt" "$OUT/host-ours.f114.txt" > "$OUT/host-ours.diff"; then
    echo "F114-probes: host diff CLEAN"
else
    echo "F114-probes: host diff MISMATCH (see $OUT/host-ours.diff)"
fi

[ -d "$SDK" ] || { echo "F114-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F114-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F114-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F114 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F114-probes: guest build into $SYSROOT/usr/local"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f114-probe" -x objective-c "$SRC/F114-probe.c" \
    -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f114-probe"
cp "$SRC/golden/f114-probe.host.txt" "$SYSROOT/usr/local/share/f114-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f114-golden.txt"
cp "$SRC/F114-gate" "$SYSROOT/usr/local/bin/F114-gate"
chmod 755 "$SYSROOT/usr/local/bin/F114-gate"
cp "$SYSROOT/usr/local/bin/f114-probe" "$OUT/guest/"
lock_release
trap - EXIT INT TERM
echo "F114-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f114-probe" "$SYSROOT/usr/local/share/f114-golden.txt" "$SYSROOT/usr/local/bin/F114-gate"
echo "F114-probes: PASS"
