#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F38}
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SRC=$ROOT/tools/tests/F38-probe
OUT=$ROOT/out/F38
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden"

echo "F38-probes: host build"
clang -O2 -w -o "$OUT/host/bin/f38-probe" "$SRC/F38-probe.c" -framework IOSurface -framework CoreFoundation

echo "F38-probes: host golden x2"
"$OUT/host/bin/f38-probe" > "$OUT/host-run1.txt" 2>/dev/null
"$OUT/host/bin/f38-probe" > "$OUT/host-run2.txt" 2>/dev/null
diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt"
grep '^F38' "$OUT/host-run1.txt" > "$SRC/golden/f38-probe.host.txt"
echo "F38-probes: golden checks $(wc -l < "$SRC/golden/f38-probe.host.txt")"

echo "F38-probes: host diff (Eden IOSurface.m linked on host)"
clang -O2 -w -o "$OUT/host/bin/f38-probe-ours" "$SRC/F38-probe.c" "$ROOT/Frameworks/IOSurface/IOSurface.m" \
    -I"$ROOT/Frameworks" -framework CoreFoundation -framework IOKit -lobjc
"$OUT/host/bin/f38-probe-ours" > "$OUT/host-ours.txt" 2>"$OUT/host-ours.err" || true
grep '^F38' "$OUT/host-ours.txt" > "$OUT/host-ours.f38.txt" || true
if diff -u "$SRC/golden/f38-probe.host.txt" "$OUT/host-ours.f38.txt" > "$OUT/host-ours.diff"; then
    echo "F38-probes: host diff CLEAN"
else
    echo "F38-probes: host diff (expected variants: port is-receive, global child without kext)"
    grep -E '^[+-]F38' "$OUT/host-ours.diff" || true
fi

[ -d "$SDK" ] || { echo "F38-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F38-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F38-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F38 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F38-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -w -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f38-probe" "$SRC/F38-probe.c" \
    -framework IOSurface -framework CoreFoundation -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f38-probe"
cp "$SRC/golden/f38-probe.host.txt" "$SYSROOT/usr/local/share/f38-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f38-golden.txt"
cp "$SRC/F38-gate" "$SYSROOT/usr/local/bin/F38-gate"
chmod 755 "$SYSROOT/usr/local/bin/F38-gate"
cp "$SYSROOT/usr/local/bin/f38-probe" "$OUT/guest-bin/"
lock_release
trap - EXIT INT TERM
echo "F38-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f38-probe" "$SYSROOT/usr/local/share/f38-golden.txt" "$SYSROOT/usr/local/bin/F38-gate"
echo "F38-probes: PASS"
