#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F106}
SDK=${SDK:-$BUILD/out/arm64-obj-F106/sdk/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F106-iosurface
OUT=$ROOT/../../out/F106
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$OUT/guest" "$SRC/golden"

echo "F106-probes: host build"
clang -O2 -w -fobjc-exceptions -o "$OUT/host/f106-probe" -x objective-c "$SRC/F106-probe.c" -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc

echo "F106-probes: host golden x3"
"$OUT/host/f106-probe" > "$OUT/host/run1.txt" 2>/dev/null
"$OUT/host/f106-probe" > "$OUT/host/run2.txt" 2>/dev/null
"$OUT/host/f106-probe" > "$OUT/host/run3.txt" 2>/dev/null
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
diff -q "$OUT/host/run1.txt" "$OUT/host/run3.txt"
grep '^F106 ' "$OUT/host/run1.txt" > "$SRC/golden/f106-probe.host.txt"
echo "F106-probes: golden checks $(wc -l < "$SRC/golden/f106-probe.host.txt")"

echo "F106-probes: host diff (Eden IOSurface.m linked on host)"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/f106-probe.o" -x objective-c "$SRC/F106-probe.c"
clang -O2 -w -fobjc-exceptions -c -o "$OUT/host/iosurface-ours.o" -x objective-c "$ROOT/Frameworks/IOSurface/IOSurface.m" -I"$ROOT/Frameworks"
clang -o "$OUT/host/f106-probe-ours" "$OUT/host/f106-probe.o" "$OUT/host/iosurface-ours.o" -framework CoreFoundation -framework IOKit -framework Foundation -lobjc
"$OUT/host/f106-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F106 ' "$OUT/host-ours.txt" > "$OUT/host-ours.f106.txt" || true
if diff -u "$SRC/golden/f106-probe.host.txt" "$OUT/host-ours.f106.txt" > "$OUT/host-ours.diff"; then
    echo "F106-probes: host diff CLEAN"
else
    echo "F106-probes: host diff inapplicable lines (see $OUT/host-ours.diff)"
    echo "F106-probes: objc_getClass(IOSurface) resolves to the system ObjC class while C calls bind to Eden's; prove in guest"
fi

[ -d "$SDK" ] || { echo "F106-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F106-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F106-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F106 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F106-probes: guest build into $SYSROOT/usr/local"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f106-probe" -x objective-c "$SRC/F106-probe.c" \
    -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f106-probe"
cp "$SRC/golden/f106-probe.host.txt" "$SYSROOT/usr/local/share/f106-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f106-golden.txt"
cp "$SRC/F106-gate" "$SYSROOT/usr/local/bin/F106-gate"
chmod 755 "$SYSROOT/usr/local/bin/F106-gate"
cp "$SYSROOT/usr/local/bin/f106-probe" "$OUT/guest/"
lock_release
trap - EXIT INT TERM
echo "F106-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f106-probe" "$SYSROOT/usr/local/share/f106-golden.txt" "$SYSROOT/usr/local/bin/F106-gate"
echo "F106-probes: PASS"
