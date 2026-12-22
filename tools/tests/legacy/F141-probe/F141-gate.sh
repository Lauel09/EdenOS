#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F141_OUT:-$ROOT/out/F141}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F141}
SHARE=/usr/local/share/f141
FONTS="Inter-Regular.ttf Inter-Bold.ttf"
FA_FONT="Font Awesome 6 Free-Regular-400.otf"
FA_GUEST="FA6-Regular.otf"

fail() {
    echo "F141-GATE FAIL $*"
    exit 1
}

if [ -x /usr/local/bin/f141-ctprobe ]; then
    MODE=guest
    OUT=${F141_OUT:-/tmp/f141}
    PROBE=/usr/local/bin/f141-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F141-ctprobe.host.txt
else
    MODE=host
    PROBE=$OUT/f141-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F141-ctprobe.host.txt
    if [ ! -x "$PROBE" ]; then
        clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
            -Wl,-flat_namespace -undefined dynamic_lookup -fblocks -Wno-deprecated-declarations \
            -framework Foundation -framework CoreText -framework CoreGraphics \
            -o "$PROBE.raw" "$HERE/F141-ctprobe.m" > "$OUT/f141-probe-build.log" 2>&1 \
            || { cat "$OUT/f141-probe-build.log"; fail "host probe build"; }
        python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f141-probe-build.log" 2>&1 \
            || { cat "$OUT/f141-probe-build.log"; fail "probe version lowering"; }
        rm -f "$PROBE.raw"
        chmod +x "$PROBE"
        codesign -s - -f "$PROBE" 2>/dev/null
    fi
fi

mkdir -p "$OUT"

if [ "$MODE" = guest ]; then
    mkdir -p "$OUT/fonts"
    for f in $FONTS; do ln -sf "$FONTDIR/$f" "$OUT/fonts/$f"; done
    ln -sf "$FONTDIR/$FA_GUEST" "$OUT/fonts/$FA_GUEST"
    FONTDIR=$OUT/fonts
else
    [ -f "$FONTDIR/$FA_GUEST" ] || ln -sf "$FA_FONT" "$FONTDIR/$FA_GUEST"
fi

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in $FONTS; do [ -f "$FONTDIR/$f" ] || fail "missing font $FONTDIR/$f"; done
[ -f "$FONTDIR/$FA_GUEST" ] || fail "missing font $FONTDIR/$FA_GUEST"

run_probe() {
    "$PROBE" "$FONTDIR" > "$1" 2>&1
    rc=$?
    echo "probe rc=$rc lines=$(wc -l < "$1" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$1"; fail "probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$1" > "$2"
}

run_probe "$OUT/f141-probe-run1.txt" "$OUT/f141-probe-run1f.txt"
run_probe "$OUT/f141-probe-run2.txt" "$OUT/f141-probe-run2f.txt"
if ! cmp -s "$OUT/f141-probe-run1f.txt" "$OUT/f141-probe-run2f.txt"; then
    diff -u "$OUT/f141-probe-run1f.txt" "$OUT/f141-probe-run2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f141-probe-run1f.txt" > "$OUT/f141-probe.diff"; then
    echo "F141-GATE FAIL probe output differs from golden:"
    head -80 "$OUT/f141-probe.diff"
    fail "host golden mismatch"
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

if [ "$MODE" = host ]; then
    clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
        -fobjc-runtime=macosx-10.15 -fblocks -Wno-deprecated-declarations \
        -I "$ROOT/Frameworks/CoreText" -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$OUT/f141-shaping-check" "$HERE/F141-shaping-check.m" "$ROOT/Frameworks/CoreText/KTShaping.m" \
        > "$OUT/f141-shaping-check-build.log" 2>&1 || { cat "$OUT/f141-shaping-check-build.log"; fail "shaping-check build"; }
    codesign -s - -f "$OUT/f141-shaping-check" 2>/dev/null
    "$OUT/f141-shaping-check" "$FONTDIR/Inter-Regular.ttf" "$FONTDIR/Inter-Bold.ttf" \
        > "$OUT/f141-shaping-check.txt" 2>&1 || fail "shaping-check run"
    if ! diff -u "$HERE/F141-shaping-check.host.txt" "$OUT/f141-shaping-check.txt" > "$OUT/f141-shaping-check.diff"; then
        echo "F141-SHAPING FAIL:"
        head -60 "$OUT/f141-shaping-check.diff"
        fail "shaping-check differs from host golden"
    fi
    echo "F141-SHAPING PASS (GSUB + GPOS runs equal Apple CoreText)"
fi

if [ "$MODE" = host ] && [ "${F141_LOCAL:-0}" = 1 ]; then
    DYLD_FRAMEWORK_PATH=$OUT/fw "$PROBE" "$FONTDIR" > "$OUT/f141-probe-local.txt" 2>&1
    rc=$?
    echo "local rc=$rc lines=$(wc -l < "$OUT/f141-probe-local.txt" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$OUT/f141-probe-local.txt"; fail "local probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$OUT/f141-probe-local.txt" > "$OUT/f141-probe-localf.txt"
    if ! diff -u "$GOLD" "$OUT/f141-probe-localf.txt" > "$OUT/f141-probe-local.diff"; then
        echo "F141-LOCAL FAIL:"
        head -100 "$OUT/f141-probe-local.diff"
        fail "our CoreText differs from golden"
    fi
    echo "F141-LOCAL PASS"
fi

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f141-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f141-exports.txt")
fi
echo "F141-GATE PASS checks=$CHECKS mode=$MODE exports=$EXPORTS"
