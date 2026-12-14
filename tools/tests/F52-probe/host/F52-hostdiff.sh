#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=${F52_OUT:-$ROOT/out/F52}
FONT=${1:-$ROOT/SystemLibrary/Fonts/TTF/Inter-Medium.ttf}
GOLD=$ROOT/tools/tests/F52-probe/F52-ctprobe.host.txt
SDK=$(xcrun --show-sdk-path)
OBJ=$OUT/host-obj
RENAME=$OUT/F52-rename.h

mkdir -p "$OBJ" "$OUT/include"
ln -sfn "$ROOT/Frameworks/CoreText" "$OUT/include/CoreText"
ln -sfn "$ROOT/Frameworks/Onyx2D" "$OUT/include/Onyx2D"

python3 - "$RENAME" "$ROOT"/Frameworks/CoreText/*.h <<'PY'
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
with open(out, 'w') as fh:
    for n in sorted(names):
        fh.write('#define %s F52_%s\n' % (n, n))
PY

CFLAGS="-isysroot $SDK -I $OUT/include -I $ROOT/Frameworks/CoreText -include $RENAME -fblocks -fobjc-runtime=macosx-10.15 -Wno-deprecated-declarations -Wno-objc-method-access"

for f in "$ROOT"/Frameworks/CoreText/*.m; do
    b=$(basename "$f" .m)
    [ "$b" = KTFont ] && continue
    clang $CFLAGS -c "$f" -o "$OBJ/$b.o"
done
for f in "$HERE"/*.m; do
    b=$(basename "$f" .m)
    clang $CFLAGS -c "$f" -o "$OBJ/$b.o"
done
clang $CFLAGS -c "$ROOT/tools/tests/F52-probe/F52-ctprobe.m" -o "$OBJ/F52-ctprobe.o"

clang -isysroot "$SDK" -framework Foundation -framework CoreGraphics -o "$OUT/F52-hostdiff" "$OBJ"/*.o

"$OUT/F52-hostdiff" "$FONT" > "$OUT/f52-hostdiff.txt" 2>&1 || { tail -5 "$OUT/f52-hostdiff.txt"; echo "F52-HOSTDIFF FAIL run"; exit 1; }
grep -v '^F52-CTPROBE-END$' "$OUT/f52-hostdiff.txt" > "$OUT/f52-hostdiff-lines.txt"
if diff -u "$GOLD" "$OUT/f52-hostdiff-lines.txt" > "$OUT/f52-hostdiff.diff"; then
    echo "F52-HOSTDIFF PASS matched=$(wc -l < "$GOLD" | tr -d ' ')"
else
    echo "F52-HOSTDIFF DIFF lines=$(grep -c '^[+-][^+-]' "$OUT/f52-hostdiff.diff" || true)"
    head -40 "$OUT/f52-hostdiff.diff"
fi
