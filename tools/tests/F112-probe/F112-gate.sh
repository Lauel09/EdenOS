#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F112_OUT:-$ROOT/out/F112}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F112}
SHARE=/usr/local/share/f112
FONTS="Inter-Regular.ttf Inter-Bold.ttf Inter-Italic.ttf Inter-BoldItalic.ttf Inter-Medium.ttf"

fail() {
    echo "F112-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f112-ctprobe ]; then
    PROBE=/usr/local/bin/f112-ctprobe
    FONTDIR=$SHARE/fonts
    GOLD=$SHARE/F112-ctprobe.host.txt
else
    PROBE=$OUT/f112-ctprobe
    FONTDIR=$OUT/fonts
    GOLD=$HERE/F112-ctprobe.host.txt
    clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
        -Wl,-flat_namespace -undefined dynamic_lookup -fblocks -Wno-deprecated-declarations \
        -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$PROBE.raw" "$HERE/F112-ctprobe.m" > "$OUT/f112-probe-build.log" 2>&1 \
        || { cat "$OUT/f112-probe-build.log"; fail "host probe build"; }
    python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f112-probe-build.log" 2>&1 \
        || { cat "$OUT/f112-probe-build.log"; fail "probe version lowering"; }
    rm -f "$PROBE.raw"
    chmod +x "$PROBE"
    codesign -s - -f "$PROBE" 2>/dev/null
fi

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in $FONTS; do [ -f "$FONTDIR/$f" ] || fail "missing font $FONTDIR/$f"; done

"$PROBE" "$FONTDIR" > "$OUT/f112-probe-1.txt" 2>&1
rc1=$?
echo "probe-1 rc=$rc1 lines=$(wc -l < "$OUT/f112-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 40 "$OUT/f112-probe-1.txt"; fail "probe run 1 exited $rc1"; }
"$PROBE" "$FONTDIR" > "$OUT/f112-probe-2.txt" 2>&1
rc2=$?
echo "probe-2 rc=$rc2 lines=$(wc -l < "$OUT/f112-probe-2.txt" | tr -d ' ')"
[ $rc2 -eq 0 ] || { tail -n 40 "$OUT/f112-probe-2.txt"; fail "probe run 2 exited $rc2"; }
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f112-probe-1.txt" > "$OUT/f112-probe-1f.txt"
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f112-probe-2.txt" > "$OUT/f112-probe-2f.txt"
if ! cmp -s "$OUT/f112-probe-1f.txt" "$OUT/f112-probe-2f.txt"; then
    diff -u "$OUT/f112-probe-1f.txt" "$OUT/f112-probe-2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f112-probe-1f.txt" > "$OUT/f112-probe.diff"; then
    echo "F112-GATE FAIL probe output differs from golden:"
    head -80 "$OUT/f112-probe.diff"
    echo "probe tail:"
    tail -n 6 "$OUT/f112-probe-1.txt"
    grep -E '^(EXC|WATCHDOG)' "$OUT/f112-probe-1.txt" || true
    exit 1
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ]; then
    PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f112-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f112-exports.txt" | tr -d ' ')
    python3 - "$OUT/f112-declared.txt" "$ROOT"/Frameworks/CoreText/*.h <<'PY'
import re, sys
out, files = sys.argv[1], sys.argv[2:]
names = set()
for f in files:
    text = open(f).read()
    for m in re.finditer(r'CORETEXT_EXPORT\s+([^;]+);', text, re.S):
        decl = m.group(1)
        fm = re.search(r'(\w+)\s*\(', decl)
        if fm:
            names.add(fm.group(1))
            continue
        cm = re.search(r'(\w+)\s*$', decl.strip())
        if cm:
            names.add(cm.group(1))
open(out, 'w').write('\n'.join(sorted(names)) + '\n')
PY
    sed 's/^_//' "$OUT/f112-exports.txt" | sort -u > "$OUT/f112-exports-noprefix.txt"
    comm -23 "$OUT/f112-declared.txt" "$OUT/f112-exports-noprefix.txt" > "$OUT/f112-missing.txt"
    [ ! -s "$OUT/f112-missing.txt" ] || { tr '\n' ' ' < "$OUT/f112-missing.txt"; fail "declared but not exported"; }
    TBD=$(xcrun --show-sdk-path 2>/dev/null)/System/Library/Frameworks/CoreText.framework/CoreText.tbd
    if [ -f "$TBD" ]; then
        python3 - "$TBD" "$OUT/f112-exports.txt" "$OUT/f112-invented.txt" <<'PY' || fail "export audit"
import re, sys
tbd, exports, invented = sys.argv[1:4]
t = open(tbd).read()
body = t.split('exports:', 1)[1]
known = set(s for s in re.findall(r"[_$][A-Za-z0-9_$.]+", body) if s.startswith('_'))
ours = [l.strip() for l in open(exports) if l.strip()]
allow = set("""_CTFrameRelease
_CTFrameRetain
_CTFramesetterRelease
_CTFramesetterRetain
_CTLineGetRunWithGlyphIndex
_CTLineRelease
_CTLineRetain
_CTRunRelease
_CTRunRetain
_CTFontManagerEnableSystemVisibleFonts
_CTFontManagerSystemVisibleFontsEnabled
_CTFontDescriptorGetSymbolicTraits
_CTFontCopyStringForGlyph
_CTFontGetMaximumAdvance
_CTFontGetTextStyle
_CTRunGetFont""".split())
bad = [s for s in ours if s not in known and s not in allow]
open(invented, 'w').write('\n'.join(bad) + ('\n' if bad else ''))
sys.exit(1 if bad else 0)
PY
        [ ! -s "$OUT/f112-invented.txt" ] || { cat "$OUT/f112-invented.txt"; fail "exported symbols not in the SDK .tbd"; }
    fi
fi

echo "F112-GATE PASS checks=$CHECKS exports=$EXPORTS"
