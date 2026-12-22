#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F162_OUT:-/Users/ariya/eden-os/out/F162}
SYSROOT=${SYSROOT:-/Users/ariya/eden-os/build/sysroot-F162}
SHARE=/usr/local/share/f162
REALFONTS="Inter-Regular.ttf Inter-Bold.ttf InterVariable.ttf Tahoma.ttf"
EDEN=0
[ "${1:-}" = "--check-eden" ] && EDEN=1

fail() {
    echo "F162-GATE FAIL $*"
    exit 1
}

norm() {
    sed -E 's/0x[0-9a-fA-F]+/0xPTR/g' "$1" > "$2"
}

if [ -x /usr/local/bin/f162-ctprobe ] && [ "${1:-}" != "--check-host" ] && [ $EDEN = 0 ]; then
    MODE=guest
    OUT=${F162_OUT:-/tmp/f162}
    PROBE=/usr/local/bin/f162-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F162-ctprobe.host.txt
else
    MODE=host
    [ $EDEN = 1 ] && MODE=eden-host
    PROBE=$OUT/f162-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F162-ctprobe.host.txt
fi

mkdir -p "$OUT"

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in $REALFONTS; do
    [ -f "$FONTDIR/$f" ] || fail "missing font $FONTDIR/$f"
done

run_probe() {
    if [ $EDEN = 1 ]; then
        DYLD_INSERT_LIBRARIES=$OUT/CoreText "$PROBE" "$FONTDIR" > "$1" 2>&1
    else
        "$PROBE" "$FONTDIR" > "$1" 2>&1
    fi
    rc=$?
    echo "probe rc=$rc lines=$(wc -l < "$1" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$1"; fail "probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$1" > "$2"
    norm "$2" "$2.norm"
}

run_probe "$OUT/f162-probe-run1.txt" "$OUT/f162-probe-run1f.txt"
run_probe "$OUT/f162-probe-run2.txt" "$OUT/f162-probe-run2f.txt"
if ! cmp -s "$OUT/f162-probe-run1f.txt.norm" "$OUT/f162-probe-run2f.txt.norm"; then
    diff -u "$OUT/f162-probe-run1f.txt.norm" "$OUT/f162-probe-run2f.txt.norm" | head -40
    fail "two probe runs differ"
fi
norm "$GOLD" "$OUT/f162-golden.norm"
if ! diff -u "$OUT/f162-golden.norm" "$OUT/f162-probe-run1f.txt.norm" > "$OUT/f162-probe.diff"; then
    echo "F162-GATE FAIL probe output differs from golden:"
    head -4000 "$OUT/f162-probe.diff"
    fail "golden mismatch"
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" 2>/dev/null | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f162-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f162-exports.txt")
fi
echo "F162-GATE PASS checks=$CHECKS mode=$MODE exports=$EXPORTS"
