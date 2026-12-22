#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F156_OUT:-$ROOT/out/F156}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F156}
SHARE=/usr/local/share/f156
REALFONTS="Inter-Regular.ttf Inter-Bold.ttf Tahoma.ttf Gurmukhi.ttf"

fail() {
    echo "F156-GATE FAIL $*"
    exit 1
}

if [ -x /usr/local/bin/f156-ctprobe ] && [ "${1:-}" != "--check-host" ]; then
    MODE=guest
    OUT=${F156_OUT:-/tmp/f156}
    PROBE=/usr/local/bin/f156-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F156-ctprobe.host.txt
else
    MODE=host
    PROBE=$OUT/f156-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F156-ctprobe.host.txt
    mkdir -p "$OUT" "$FONTDIR"
    python3 "$HERE/mkfont.py" "$FONTDIR" > "$OUT/f156-mkfont.log" 2>&1 \
        || { cat "$OUT/f156-mkfont.log"; fail "synth font generation"; }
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
if [ ! -f "$FONTDIR/KhmerSangamMN.ttf" ]; then
    if [ -f "/System/Library/Fonts/Supplemental/Khmer Sangam MN.ttf" ]; then cp -f "/System/Library/Fonts/Supplemental/Khmer Sangam MN.ttf" "$FONTDIR/KhmerSangamMN.ttf"; fi
fi
    if [ ! -x "$PROBE" ] || [ "$HERE/F156-ctprobe.m" -nt "$PROBE" ]; then
        clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
            -Wl,-flat_namespace -undefined dynamic_lookup -fblocks -Wno-deprecated-declarations \
            -framework Foundation -framework CoreText -framework CoreGraphics \
            -o "$PROBE.raw" "$HERE/F156-ctprobe.m" > "$OUT/f156-probe-build.log" 2>&1 \
            || { cat "$OUT/f156-probe-build.log"; fail "host probe build"; }
        python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f156-probe-build.log" 2>&1 \
            || { cat "$OUT/f156-probe-build.log"; fail "probe version lowering"; }
        rm -f "$PROBE.raw"
        chmod +x "$PROBE"
        codesign -s - -f "$PROBE" 2>/dev/null
    fi
fi

mkdir -p "$OUT"

[ -f "$GOLD" ] || fail "missing golden $GOLD"
[ -f "$FONTDIR/cases.txt" ] || fail "missing manifest $FONTDIR/cases.txt"
for f in $REALFONTS; do [ -f "$FONTDIR/$f" ] || fail "missing font $FONTDIR/$f"; done
[ -f "$FONTDIR/KhmerSangamMN.ttf" ] || fail "missing font KhmerSangamMN.ttf"

run_probe() {
    "$PROBE" "$FONTDIR" > "$1" 2>&1
    rc=$?
    echo "probe rc=$rc lines=$(wc -l < "$1" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$1"; fail "probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$1" > "$2"
}

run_probe "$OUT/f156-probe-run1.txt" "$OUT/f156-probe-run1f.txt"
run_probe "$OUT/f156-probe-run2.txt" "$OUT/f156-probe-run2f.txt"
if ! cmp -s "$OUT/f156-probe-run1f.txt" "$OUT/f156-probe-run2f.txt"; then
    diff -u "$OUT/f156-probe-run1f.txt" "$OUT/f156-probe-run2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f156-probe-run1f.txt" > "$OUT/f156-probe.diff"; then
    echo "F156-GATE FAIL probe output differs from golden:"
    head -100 "$OUT/f156-probe.diff"
    fail "host golden mismatch"
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" 2>/dev/null | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f156-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f156-exports.txt")
fi
echo "F156-GATE PASS checks=$CHECKS mode=$MODE exports=$EXPORTS"
