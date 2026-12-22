#!/bin/sh
# D1 parser fuzz: the NIBArchive byte-walker must survive chunked, truncated
# and flipped archives without hanging or crashing (AGENTS.md, "Fuzz anything
# that parses or transforms data").  Uses the Apple host probe; the guest
# compiles the identical D1NibArchiveCore.h (proved by D1-gate1.sh).
# Usage: sh tools/tests/D1-fuzz.sh [out/D1-fuzz]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D1-fuzz}
cd "$ROOT" || exit 1
mkdir -p "$OUT/mutants" "$OUT/host"
clang -O0 -I"$ROOT/Frameworks/AppKit/nib.subproj" \
    -o "$OUT/host/D1-nibdump" tools/tests/D1-nibdump.c
BASE=$(find /System/Library/CoreServices/Finder.app -name BrowserWindow.nib -type f | head -1)
[ -n "$BASE" ] || { echo "D1-fuzz: FAIL no base nib"; exit 1; }
python3 - "$BASE" "$OUT/mutants" <<'PY'
import os, random, sys
src, dst = sys.argv[1:3]
d = open(src, 'rb').read()
random.seed(11)
n = 0
def write(b):
    global n
    n += 1
    open(os.path.join(dst, 'm%03d.nib' % n), 'wb').write(b)
# truncate at every structural boundary and at random points
for k in (0, 1, 9, 10, 49, 50, 54, 60, len(d)//4, len(d)//2, len(d)-5, len(d)-1):
    write(d[:max(0, k)])
for _ in range(20):
    write(d[:random.randrange(0, len(d))])
# single-byte and burst flips in header and table regions
for off in (0, 9, 10, 14, 18, 22, 26, 30, 34, 38, 42, 46, 50, 80):
    b = bytearray(d); b[off % len(b)] ^= 0xff; write(bytes(b))
for _ in range(20):
    b = bytearray(d)
    for __ in range(random.randrange(1, 9)):
        b[random.randrange(len(b))] = random.randrange(256)
    write(bytes(b))
# LNE trailer and empty archive variants
write(d + b'LNE\0')
write(b'NIBArchive' + b'\0' * 40)
print(n)
PY
COUNT=$(ls "$OUT/mutants" | wc -l | tr -d ' ')
timeout 120 "$OUT/host/D1-nibdump" --digest "$OUT"/mutants/*.nib > "$OUT/host/digest.txt" || {
    echo "D1-fuzz: FAIL probe hung or crashed"; exit 1; }
LINES=$(grep -c '^D1NIB m' "$OUT/host/digest.txt" || true)
[ "$LINES" -eq "$COUNT" ] || {
    echo "D1-fuzz: FAIL outputs $LINES for $COUNT mutants"; exit 1; }
timeout 120 "$OUT/host/D1-nibdump" "$OUT"/mutants/*.nib > "$OUT/host/dump.txt" || {
    echo "D1-fuzz: FAIL full dump hung or crashed"; exit 1; }
BEG=$(grep -c '^NIBARCHIVE' "$OUT/host/dump.txt" || true)
END=$(grep -c '^END$' "$OUT/host/dump.txt" || true)
[ "$BEG" -eq "$COUNT" ] && [ "$END" -eq "$COUNT" ] || {
    echo "D1-fuzz: FAIL malformed dump (beg=$BEG end=$END want=$COUNT)"; exit 1; }
echo "D1-fuzz: PASS ($COUNT truncated/flipped/chunked inputs parsed without hang or crash)"
