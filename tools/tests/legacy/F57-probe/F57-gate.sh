#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F57_OUT:-$ROOT/out/F57}
SYSROOT=${SYSROOT:-$ROOT/../build/sysroot-F57}
GOLD=$HERE/F57-ctprobe.host.txt
PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
SHARE=/usr/local/share/f57

fail() {
    echo "F57-GATE FAIL $*"
    exit 1
}

materialize() {
    # materialize <repo path> <destination>
    [ -f "$ROOT/$1" ] && { echo "$ROOT/$1"; return; }
    [ -f "$2" ] || { mkdir -p "$(dirname "$2")"; git -C "$ROOT" show "HEAD:$1" > "$2" 2>/dev/null; }
    echo "$2"
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f57-ctprobe ]; then
    PROBE=/usr/local/bin/f57-ctprobe
    TEXT=$SHARE/Inter-Medium.ttf
    SERIF=$SHARE/C059-Roman.ttf
    MONO=$SHARE/NimbusMonoPS-Regular.ttf
    SYMBOL=$SHARE/D050000L.ttf
    COLL=$SHARE/Inter.ttc
    [ -f "$GOLD" ] || GOLD=/usr/local/share/f57-ctprobe.host.txt
else
    PROBE=$OUT/f57-ctprobe
    clang -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$PROBE" "$HERE/F57-ctprobe.m" > "$OUT/f57-probe-build.log" 2>&1 \
        || { cat "$OUT/f57-probe-build.log"; fail "host probe build"; }
    TEXT=$(materialize SystemLibrary/Fonts/TTF/Inter-Medium.ttf "$OUT/fonts/Inter-Medium.ttf")
    SERIF=$(materialize SystemLibrary/Fonts/TTF/C059-Roman.ttf "$OUT/fonts/C059-Roman.ttf")
    MONO=$(materialize SystemLibrary/Fonts/TTF/NimbusMonoPS-Regular.ttf "$OUT/fonts/NimbusMonoPS-Regular.ttf")
    SYMBOL=$(materialize SystemLibrary/Fonts/TTF/D050000L.ttf "$OUT/fonts/D050000L.ttf")
    COLL=$(materialize SystemLibrary/Fonts/Inter.ttc "$OUT/fonts/Inter.ttc")
fi

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in "$TEXT" "$SERIF" "$MONO" "$SYMBOL" "$COLL"; do
    [ -f "$f" ] || fail "missing font $f"
done

"$PROBE" "$TEXT" "$SERIF" "$MONO" "$SYMBOL" "$COLL" > "$OUT/f57-probe-1.txt" 2>&1 || { rc=$?; wc -l "$OUT/f57-probe-1.txt"; tail -n 40 "$OUT/f57-probe-1.txt"; fail "probe run 1 exited $rc"; }
"$PROBE" "$TEXT" "$SERIF" "$MONO" "$SYMBOL" "$COLL" > "$OUT/f57-probe-2.txt" 2>&1 || { rc=$?; wc -l "$OUT/f57-probe-2.txt"; tail -n 40 "$OUT/f57-probe-2.txt"; fail "probe run 2 exited $rc"; }
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f57-probe-1.txt" > "$OUT/f57-probe-1f.txt"
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f57-probe-2.txt" > "$OUT/f57-probe-2f.txt"
if ! cmp -s "$OUT/f57-probe-1f.txt" "$OUT/f57-probe-2f.txt"; then
    diff -u "$OUT/f57-probe-1f.txt" "$OUT/f57-probe-2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f57-probe-1f.txt" > "$OUT/f57-probe.diff"; then
    echo "F57-GATE FAIL probe output differs from golden:"
    head -80 "$OUT/f57-probe.diff"
    exit 1
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$PROBE_DYLIB" ]; then
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f57-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f57-exports.txt" | tr -d ' ')
    python3 - "$OUT/f57-declared.txt" "$ROOT"/Frameworks/CoreText/*.h <<'PY'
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
    sed 's/^_//' "$OUT/f57-exports.txt" | sort -u > "$OUT/f57-exports-noprefix.txt"
    comm -23 "$OUT/f57-declared.txt" "$OUT/f57-exports-noprefix.txt" > "$OUT/f57-missing.txt"
    [ ! -s "$OUT/f57-missing.txt" ] || { tr '\n' ' ' < "$OUT/f57-missing.txt"; fail "declared but not exported"; }
    nm -u "$PROBE" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f57-probe-undefined.txt"
    comm -23 "$OUT/f57-probe-undefined.txt" "$OUT/f57-exports.txt" > "$OUT/f57-unresolved.txt"
    [ ! -s "$OUT/f57-unresolved.txt" ] || { tr '\n' ' ' < "$OUT/f57-unresolved.txt"; fail "probe needs symbols CoreText does not export"; }
    TBD=$(xcrun --show-sdk-path 2>/dev/null)/System/Library/Frameworks/CoreText.framework/CoreText.tbd
    if [ -f "$TBD" ]; then
        python3 - "$TBD" "$OUT/f57-exports.txt" "$OUT/f57-invented.txt" <<'PY' || fail "export audit"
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
        [ ! -s "$OUT/f57-invented.txt" ] || { cat "$OUT/f57-invented.txt"; fail "exported symbols not in the SDK .tbd"; }
    fi
fi

echo "F57-GATE PASS checks=$CHECKS exports=$EXPORTS"
