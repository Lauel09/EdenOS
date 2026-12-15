#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F99_OUT:-$ROOT/out/F99}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F99}
GOLD=$HERE/F99-ctprobe.host.txt
PROBE_DYLIB=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText
SHARE=/usr/local/share/f99

fail() {
    echo "F99-GATE FAIL $*"
    exit 1
}

materialize() {
    # materialize <repo path> <destination>
    [ -f "$ROOT/$1" ] && { echo "$ROOT/$1"; return; }
    [ -f "$2" ] || { mkdir -p "$(dirname "$2")"; git -C "$ROOT" show "HEAD:$1" > "$2" 2>/dev/null; }
    echo "$2"
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f99-ctprobe ]; then
    PROBE=/usr/local/bin/f99-ctprobe
    TEXT=$SHARE/Inter-Medium.ttf
    SERIF=$SHARE/C059-Roman.ttf
    MONO=$SHARE/NimbusMonoPS-Regular.ttf
    COLL=$SHARE/Inter.ttc
    HEB=$SHARE/SFHebrew.ttf
    AVE=$SHARE/NotoSansAvestan-Regular.ttf
    [ -f "$GOLD" ] || GOLD=$SHARE/F99-ctprobe.host.txt
else
    PROBE=$OUT/f99-ctprobe
    clang -target arm64-apple-darwin -isysroot "$(xcrun --show-sdk-path)" -mmacosx-version-min=11.0 \
        -Wl,-flat_namespace -undefined dynamic_lookup \
        -framework Foundation -framework CoreText -framework CoreGraphics \
        -o "$PROBE.raw" "$HERE/F99-ctprobe.m" > "$OUT/f78-probe-build.log" 2>&1 \
        || { cat "$OUT/f78-probe-build.log"; fail "host probe build"; }
    python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$PROBE.raw" "$PROBE" >> "$OUT/f78-probe-build.log" 2>&1 \
        || { cat "$OUT/f78-probe-build.log"; fail "probe version lowering"; }
    rm -f "$PROBE.raw"
    chmod +x "$PROBE"
    codesign -s - -f "$PROBE" 2>/dev/null
    TEXT=$(materialize SystemLibrary/Fonts/TTF/Inter-Medium.ttf "$OUT/fonts/Inter-Medium.ttf")
    SERIF=$(materialize SystemLibrary/Fonts/TTF/C059-Roman.ttf "$OUT/fonts/C059-Roman.ttf")
    MONO=$(materialize SystemLibrary/Fonts/TTF/NimbusMonoPS-Regular.ttf "$OUT/fonts/NimbusMonoPS-Regular.ttf")
    COLL=$(materialize SystemLibrary/Fonts/Inter.ttc "$OUT/fonts/Inter.ttc")
    HEB=$OUT/fonts/SFHebrew.ttf
    [ -f "$HEB" ] || HEB=/System/Library/Fonts/SFHebrew.ttf
    AVE=$OUT/fonts/NotoSansAvestan-Regular.ttf
    [ -f "$AVE" ] || AVE=/System/Library/Fonts/Supplemental/NotoSansAvestan-Regular.ttf
fi

[ -f "$GOLD" ] || fail "missing golden $GOLD"
for f in "$TEXT"; do
    [ -f "$f" ] || fail "missing font $f"
done

"$PROBE" "$TEXT" > "$OUT/f99-probe-1.txt" 2>&1
rc1=$?
echo "probe-1 rc=$rc1 lines=$(wc -l < "$OUT/f99-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 40 "$OUT/f99-probe-1.txt"; fail "probe run 1 exited $rc1"; }
"$PROBE" "$TEXT" > "$OUT/f99-probe-2.txt" 2>&1
rc2=$?
echo "probe-2 rc=$rc2 lines=$(wc -l < "$OUT/f99-probe-2.txt" | tr -d ' ')"
[ $rc2 -eq 0 ] || { tail -n 40 "$OUT/f99-probe-2.txt"; fail "probe run 2 exited $rc2"; }
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f99-probe-1.txt" > "$OUT/f99-probe-1f.txt"
grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f99-probe-2.txt" > "$OUT/f99-probe-2f.txt"
if ! cmp -s "$OUT/f99-probe-1f.txt" "$OUT/f99-probe-2f.txt"; then
    diff -u "$OUT/f99-probe-1f.txt" "$OUT/f99-probe-2f.txt" | head -20
    fail "two probe runs differ"
fi
if ! diff -u "$GOLD" "$OUT/f99-probe-1f.txt" > "$OUT/f78-probe.diff"; then
    echo "F99-GATE FAIL probe output differs from golden:"
    head -80 "$OUT/f78-probe.diff"
    echo "probe tail:"
    tail -n 6 "$OUT/f99-probe-1.txt"
    grep -E '^(EXC|WATCHDOG)' "$OUT/f99-probe-1.txt" || true
    echo "disk: $(df -k "$OUT" | tail -1)"
    exit 1
fi
CHECKS=$(wc -l < "$GOLD" | tr -d ' ')

EXPORTS=staged-not-present
if [ -f "$PROBE_DYLIB" ]; then
    nm -gU "$PROBE_DYLIB" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f99-exports.txt"
    EXPORTS=$(wc -l < "$OUT/f99-exports.txt" | tr -d ' ')
    python3 - "$OUT/f99-declared.txt" "$ROOT"/Frameworks/CoreText/*.h <<'PY'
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
    sed 's/^_//' "$OUT/f99-exports.txt" | sort -u > "$OUT/f99-exports-noprefix.txt"
    comm -23 "$OUT/f99-declared.txt" "$OUT/f99-exports-noprefix.txt" > "$OUT/f99-missing.txt"
    [ ! -s "$OUT/f99-missing.txt" ] || { tr '\n' ' ' < "$OUT/f99-missing.txt"; fail "declared but not exported"; }
    nm -u "$PROBE" | awk '{print $NF}' | grep -E '^_(CT|kCT)' | sort -u > "$OUT/f99-probe-undefined.txt"
    comm -23 "$OUT/f99-probe-undefined.txt" "$OUT/f99-exports.txt" > "$OUT/f99-unresolved.txt"
    [ ! -s "$OUT/f99-unresolved.txt" ] || { tr '\n' ' ' < "$OUT/f99-unresolved.txt"; fail "probe needs symbols CoreText does not export"; }
    TBD=$(xcrun --show-sdk-path 2>/dev/null)/System/Library/Frameworks/CoreText.framework/CoreText.tbd
    if [ -f "$TBD" ]; then
        python3 - "$TBD" "$OUT/f99-exports.txt" "$OUT/f99-invented.txt" <<'PY' || fail "export audit"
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
        [ ! -s "$OUT/f99-invented.txt" ] || { cat "$OUT/f99-invented.txt"; fail "exported symbols not in the SDK .tbd"; }
    fi
fi

echo "F99-GATE PASS checks=$CHECKS exports=$EXPORTS"
