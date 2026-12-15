#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F89}
SDK=${SDK:-$BUILD/out/arm64-obj-F89/sdk/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F89-iosurface
OUT=$ROOT/../../out/F89
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$OUT/guest" "$SRC/golden"

echo "F89-probes: host build"
clang -O2 -w -fobjc-exceptions -o "$OUT/host/f89-probe" -x objective-c "$SRC/F89-probe.c" -framework IOSurface -framework CoreFoundation -framework Foundation -lobjc

echo "F89-probes: host golden x2"
"$OUT/host/f89-probe" > "$OUT/host/run1.txt" 2>/dev/null
"$OUT/host/f89-probe" > "$OUT/host/run2.txt" 2>/dev/null
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt"
grep '^F89 ' "$OUT/host/run1.txt" > "$SRC/golden/f89-probe.host.txt"
echo "F89-probes: golden checks $(wc -l < "$SRC/golden/f89-probe.host.txt")"

echo "F89-probes: host diff (Eden IOSurface.m linked on host)"
clang -O2 -w -fobjc-exceptions -o "$OUT/host/f89-probe-ours" -x objective-c "$SRC/F89-probe.c" "$ROOT/Frameworks/IOSurface/IOSurface.m" \
    -I"$ROOT/Frameworks" -framework CoreFoundation -framework IOKit -framework Foundation -lobjc
"$OUT/host/f89-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F89 ' "$OUT/host-ours.txt" > "$OUT/host-ours.f89.txt" || true
if diff -u "$SRC/golden/f89-probe.host.txt" "$OUT/host-ours.f89.txt" > "$OUT/host-ours.diff"; then
    echo "F89-probes: host diff CLEAN"
else
    echo "F89-probes: host diff (see $OUT/host-ours.diff)"
    grep -E '^[+-]F89' "$OUT/host-ours.diff" || true
fi

[ -d "$SDK" ] || { echo "F89-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F89-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F89-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F89 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F89-probes: guest build into $SYSROOT/usr/local"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f89-probe" -x objective-c "$SRC/F89-probe.c" \
    -framework IOSurface -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f89-probe"
cp "$SRC/golden/f89-probe.host.txt" "$SYSROOT/usr/local/share/f89-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f89-golden.txt"
cp "$SRC/F89-gate" "$SYSROOT/usr/local/bin/F89-gate"
chmod 755 "$SYSROOT/usr/local/bin/F89-gate"
cp "$SYSROOT/usr/local/bin/f89-probe" "$OUT/guest/"
lock_release
trap - EXIT INT TERM
echo "F89-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f89-probe" "$SYSROOT/usr/local/share/f89-golden.txt" "$SYSROOT/usr/local/bin/F89-gate"
echo "F89-probes: PASS"
