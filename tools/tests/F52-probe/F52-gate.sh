#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F52_OUT:-$ROOT/out/F52}
SYSROOT=${SYSROOT:-$ROOT/../build/sysroot-F52}
GOLD=$HERE/F52-ctprobe.host.txt
PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
FONT=${F52_FONT:-}

fail() {
    echo "F52-GATE FAIL $*"
    exit 1
}

if [ -x /usr/local/bin/f52-ctprobe ]; then
    PROBE=/usr/local/bin/f52-ctprobe
    [ -n "${F52_OUT:-}" ] || OUT=/tmp/f52-gate
    mkdir -p "$OUT"
    [ -n "$FONT" ] || FONT=/System/Library/Fonts/Inter-Medium.ttf
    [ -f "$GOLD" ] || GOLD=/usr/local/share/f52-ctprobe.host.txt
else
    mkdir -p "$OUT"
    PROBE=$OUT/f52-ctprobe
    clang -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$PROBE" "$HERE/F52-ctprobe.m" > "$OUT/f52-probe-build.log" 2>&1 \
        || { cat "$OUT/f52-probe-build.log"; fail "host probe build"; }
    if [ -z "$FONT" ]; then
        FONT=$ROOT/SystemLibrary/Fonts/TTF/Inter-Medium.ttf
        if [ ! -f "$FONT" ]; then
            FONT=$OUT/Inter-Medium.ttf
            [ -f "$FONT" ] || git -C "$ROOT" show HEAD:SystemLibrary/Fonts/TTF/Inter-Medium.ttf > "$FONT" 2>/dev/null
        fi
    fi
fi

[ -f "$GOLD" ] || fail "missing golden $GOLD"
[ -f "$FONT" ] || fail "missing font file $FONT"

"$PROBE" "$FONT" > "$OUT/f52-probe-1.txt" 2>&1 || { rc=$?; wc -l "$OUT/f52-probe-1.txt"; tail -n 40 "$OUT/f52-probe-1.txt"; fail "probe run 1 exited $rc"; }
"$PROBE" "$FONT" > "$OUT/f52-probe-2.txt" 2>&1 || { rc=$?; wc -l "$OUT/f52-probe-2.txt"; tail -n 40 "$OUT/f52-probe-2.txt"; fail "probe run 2 exited $rc"; }
# Drop stderr chatter that is not a check line: NSLog timestamp banners
# (guest O2Font fallback notices carry time+pid) and EDEN-UNIMPL notes.
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]' "$OUT/f52-probe-1.txt" > "$OUT/f52-probe-1f.txt"
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]' "$OUT/f52-probe-2.txt" > "$OUT/f52-probe-2f.txt"
if ! cmp -s "$OUT/f52-probe-1f.txt" "$OUT/f52-probe-2f.txt"; then
    diff -u "$OUT/f52-probe-1f.txt" "$OUT/f52-probe-2f.txt" | head -20
    fail "two probe runs differ"
fi
grep -q '^F52-CTPROBE-END$' "$OUT/f52-probe-1f.txt" || fail "probe did not reach the end marker"
grep -v '^F52-CTPROBE-END$' "$OUT/f52-probe-1f.txt" > "$OUT/f52-probe.txt"
if ! diff -u "$GOLD" "$OUT/f52-probe.txt" > "$OUT/f52-probe.diff"; then
    echo "F52-GATE FAIL probe output differs from golden:"
    head -12 "$OUT/f52-probe.diff"
    exit 1
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$PROBE_DYLIB" ]; then
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f52-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f52-exports.txt" | tr -d ' ')
    python3 - "$OUT/f52-declared.txt" "$ROOT"/Frameworks/CoreText/*.h <<'PY'
import re, sys
out, files = sys.argv[1], sys.argv[2:]
names = set()
for f in files:
    for line in open(f):
        line = line.strip()
        if not line.startswith('CORETEXT_EXPORT'):
            continue
        m = re.search(r'(\w+)\s*\(', line) if '(' in line else re.search(r'(\w+)\s*;', line)
        if m:
            names.add(m.group(1))
open(out, 'w').write('\n'.join(sorted(names)) + '\n')
PY
    sed 's/^_//' "$OUT/f52-exports.txt" | sort -u > "$OUT/f52-exports-noprefix.txt"
    comm -23 "$OUT/f52-declared.txt" "$OUT/f52-exports-noprefix.txt" > "$OUT/f52-missing.txt"
    [ ! -s "$OUT/f52-missing.txt" ] || { tr '\n' ' ' < "$OUT/f52-missing.txt"; fail "declared but not exported"; }
    nm -u "$PROBE" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f52-probe-undefined.txt"
    comm -23 "$OUT/f52-probe-undefined.txt" "$OUT/f52-exports.txt" > "$OUT/f52-unresolved.txt"
    [ ! -s "$OUT/f52-unresolved.txt" ] || { tr '\n' ' ' < "$OUT/f52-unresolved.txt"; fail "probe needs symbols CoreText does not export"; }
    TBD=$(xcrun --show-sdk-path 2>/dev/null)/System/Library/Frameworks/CoreText.framework/CoreText.tbd
    if [ -f "$TBD" ]; then
        python3 - "$TBD" "$OUT/f52-exports.txt" "$OUT/f52-invented.txt" <<'PY' || fail "export audit"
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
_CTRunRetain""".split())
bad = [s for s in ours if s not in known and s not in allow]
open(invented, 'w').write('\n'.join(bad) + ('\n' if bad else ''))
sys.exit(1 if bad else 0)
PY
        [ ! -s "$OUT/f52-invented.txt" ] || { cat "$OUT/f52-invented.txt"; fail "exported symbols not in the SDK .tbd"; }
    fi
fi

echo "F52-GATE PASS checks=$CHECKS exports=$EXPORTS"
