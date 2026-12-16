#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F158_OUT:-$ROOT/out/F158}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F158}
SHARE=/usr/local/share/f158
REALFONTS="Inter-Regular.ttf Inter-Bold.ttf Tahoma.ttf"
EDEN=0
[ "${1:-}" = "--check-eden" ] && EDEN=1

fail() {
    echo "F158-GATE FAIL $*"
    exit 1
}

if [ -x /usr/local/bin/f158-ctprobe ] && [ "${1:-}" != "--check-host" ] && [ $EDEN = 0 ]; then
    MODE=guest
    OUT=${F158_OUT:-/tmp/f158}
    PROBE=/usr/local/bin/f158-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F158-ctprobe.host.txt
else
    MODE=host
    [ $EDEN = 1 ] && MODE=eden-host
    PROBE=$OUT/f158-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F158-ctprobe.host.txt
    mkdir -p "$OUT" "$FONTDIR"
    for f in $REALFONTS; do
        if [ -f "$ROOT/SystemLibrary/Fonts/TTF/$f" ]; then
            cp -f "$ROOT/SystemLibrary/Fonts/TTF/$f" "$FONTDIR/$f"
        elif [ -f "/System/Library/Fonts/$f" ]; then
            cp -f "/System/Library/Fonts/$f" "$FONTDIR/$f"
        elif [ -f "/System/Library/Fonts/Supplemental/$f" ]; then
            cp -f "/System/Library/Fonts/Supplemental/$f" "$FONTDIR/$f"
        elif [ ! -f "$FONTDIR/$f" ]; then
            git -C "$ROOT" show "HEAD:SystemLibrary/Fonts/TTF/$f" > "$FONTDIR/$f"
        fi
    done
    if [ ! -x "$PROBE" ] || [ "$HERE/F158-ctprobe.m" -nt "$PROBE" ]; then
        clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
            -Wl,-flat_namespace -undefined dynamic_lookup -fblocks -Wno-deprecated-declarations \
            -framework Foundation -framework CoreText -framework CoreGraphics \
            -o "$PROBE.raw" "$HERE/F158-ctprobe.m" > "$OUT/f158-probe-build.log" 2>&1 \
            || { cat "$OUT/f158-probe-build.log"; fail "host probe build"; }
        python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f158-probe-build.log" 2>&1 \
            || { cat "$OUT/f158-probe-build.log"; fail "probe version lowering"; }
        rm -f "$PROBE.raw"
        chmod +x "$PROBE"
        codesign -s - -f "$PROBE" 2>/dev/null
    fi
fi

mkdir -p "$OUT"

[ -f "$GOLD" ] || fail "missing golden $GOLD"
[ -f "$FONTDIR/Inter-Regular.ttf" ] || fail "missing font $FONTDIR/Inter-Regular.ttf"
[ -f "$FONTDIR/Inter-Bold.ttf" ] || fail "missing font $FONTDIR/Inter-Bold.ttf"
[ -f "$FONTDIR/Tahoma.ttf" ] || fail "missing font $FONTDIR/Tahoma.ttf"

run_probe() {
    if [ $EDEN = 1 ]; then
        DYLD_INSERT_LIBRARIES=$OUT/CoreText-eden "$PROBE" "$FONTDIR" > "$1" 2>&1
    else
        "$PROBE" "$FONTDIR" > "$1" 2>&1
    fi
    rc=$?
    echo "probe rc=$rc lines=$(wc -l < "$1" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$1"; fail "probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$1" > "$2"
}

run_probe "$OUT/f158-probe-run1.txt" "$OUT/f158-probe-run1f.txt"
run_probe "$OUT/f158-probe-run2.txt" "$OUT/f158-probe-run2f.txt"
if ! cmp -s "$OUT/f158-probe-run1f.txt" "$OUT/f158-probe-run2f.txt"; then
    diff -u "$OUT/f158-probe-run1f.txt" "$OUT/f158-probe-run2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f158-probe-run1f.txt" > "$OUT/f158-probe.diff"; then
    echo "F158-GATE FAIL probe output differs from golden:"
    head -400 "$OUT/f158-probe.diff"
    fail "golden mismatch"
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" 2>/dev/null | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f158-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f158-exports.txt")
fi
echo "F158-GATE PASS checks=$CHECKS mode=$MODE exports=$EXPORTS"
