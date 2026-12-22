#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F128_OUT:-$ROOT/../../out/F128}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F128}
SHARE=/usr/local/share/f128
FONTS="Inter-Regular.ttf Inter-Bold.ttf"

fail() {
    echo "F128-GATE FAIL $*"
    exit 1
}

if [ -x /usr/local/bin/f128-ctprobe ]; then
    MODE=guest
    OUT=${F128_OUT:-/tmp/f128}
    PROBE=/usr/local/bin/f128-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F128-ctprobe.host.txt
else
    MODE=host
    PROBE=$OUT/f128-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F128-ctprobe.host.txt
    if [ ! -x "$PROBE" ]; then
        clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
            -Wl,-flat_namespace -undefined dynamic_lookup -fblocks -Wno-deprecated-declarations \
            -framework Foundation -framework CoreText -framework CoreGraphics \
            -o "$PROBE.raw" "$HERE/F128-ctprobe.m" > "$OUT/f128-probe-build.log" 2>&1 \
            || { cat "$OUT/f128-probe-build.log"; fail "host probe build"; }
        python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f128-probe-build.log" 2>&1 \
            || { cat "$OUT/f128-probe-build.log"; fail "probe version lowering"; }
        rm -f "$PROBE.raw"
        chmod +x "$PROBE"
        codesign -s - -f "$PROBE" 2>/dev/null
    fi
fi

mkdir -p "$OUT"

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in $FONTS; do [ -f "$FONTDIR/$f" ] || fail "missing font $FONTDIR/$f"; done

run_probe() {
    "$PROBE" "$FONTDIR" > "$1" 2>&1
    rc=$?
    echo "probe rc=$rc lines=$(wc -l < "$1" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$1"; fail "probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$1" > "$2"
}

run_probe "$OUT/f128-probe-run1.txt" "$OUT/f128-probe-run1f.txt"
run_probe "$OUT/f128-probe-run2.txt" "$OUT/f128-probe-run2f.txt"
if ! cmp -s "$OUT/f128-probe-run1f.txt" "$OUT/f128-probe-run2f.txt"; then
    diff -u "$OUT/f128-probe-run1f.txt" "$OUT/f128-probe-run2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f128-probe-run1f.txt" > "$OUT/f128-probe.diff"; then
    echo "F128-GATE FAIL probe output differs from golden:"
    head -80 "$OUT/f128-probe.diff"
    fail "host golden mismatch"
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

if [ "$MODE" = host ]; then
    clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
        -fobjc-runtime=macosx-10.15 -fblocks -Wno-deprecated-declarations \
        -I "$ROOT/Frameworks/CoreText" -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$OUT/f128-gpos-check" "$HERE/F128-gpos-check.m" "$ROOT/Frameworks/CoreText/KTShaping.m" \
        > "$OUT/f128-gpos-check-build.log" 2>&1 || { cat "$OUT/f128-gpos-check-build.log"; fail "gpos-check build"; }
    codesign -s - -f "$OUT/f128-gpos-check" 2>/dev/null
    "$OUT/f128-gpos-check" "$FONTDIR/Inter-Regular.ttf" > "$OUT/f128-gpos-check.txt" 2>&1 || fail "gpos-check run"
    for entry in "Wol:kd" "AVATAR To. Wol:mx" "office ffi fi:ld"; do
        word=${entry%:*}
        tag=${entry#*:}
        host=$(sed -n "s/^$tag: w=\([0-9.]*\).*/\1/p" "$GOLD")
        ours=$(sed -n "s/^$word: pts@17=\([0-9.]*\)$/\1/p" "$OUT/f128-gpos-check.txt")
        [ -n "$host" ] && [ -n "$ours" ] || fail "gpos-check missing $word"
        awk -v a="$host" -v b="$ours" 'BEGIN { d = a - b; if (d < 0) d = -d; exit !(d < 0.001) }' \
            || fail "gpos $word $ours != host $host"
    done
    echo "F128-GPOS PASS (Wol/mx/ld sums equal the host golden)"
fi

if [ "$MODE" = host ] && [ "${F128_LOCAL:-0}" = 1 ]; then
    DYLD_FRAMEWORK_PATH=$OUT/fw "$PROBE" "$FONTDIR" > "$OUT/f128-probe-local.txt" 2>&1
    rc=$?
    echo "local rc=$rc lines=$(wc -l < "$OUT/f128-probe-local.txt" | tr -d ' ')"
    [ $rc -eq 0 ] || { tail -n 40 "$OUT/f128-probe-local.txt"; fail "local probe exited $rc"; }
    grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|^\[EDEN-UNIMPL-|NOT IMPLEMENTED' "$OUT/f128-probe-local.txt" > "$OUT/f128-probe-localf.txt"
    if ! diff -u "$GOLD" "$OUT/f128-probe-localf.txt" > "$OUT/f128-probe-local.diff"; then
        echo "F128-LOCAL FAIL:"
        head -100 "$OUT/f128-probe-local.diff"
        fail "our CoreText differs from golden"
    fi
    echo "F128-LOCAL PASS"
fi

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f128-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f128-exports.txt")
fi
echo "F128-GATE PASS checks=$CHECKS mode=$MODE exports=$EXPORTS"
