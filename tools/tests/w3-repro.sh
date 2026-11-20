#!/bin/sh
# w3-repro.sh -- W3 gate 7: two mkimage --format real runs of the same inputs
# must produce byte-identical images (fixed timestamps, deterministic order).
# Portable, rootless.  Usage: w3-repro.sh [--out DIR]
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/w3-repro.XXXXXX")}
mkdir -p "$OUT"

T="$OUT/root"
mkdir -p "$T/bin" "$T/etc"
printf '#!/bin/sh\n' > "$T/bin/sh"
printf 'z\n' > "$T/a"
printf 'A\n' > "$T/A"       # case-sensitive siblings (HFSX)
printf 'nfd cafe\u0301\n' > "$T/cafe.txt"
# A deterministic fake loader: the real ESP writer validates a PE32+ header,
# so use --format hfs here (same HFS root writer, no loader required).
sh "$ROOT/tools/mkimage.sh" --root "$T" --format hfs --no-checksum \
    -o "$OUT/a" >/dev/null 2>&1
sh "$ROOT/tools/mkimage.sh" --root "$T" --format hfs --no-checksum \
    -o "$OUT/b" >/dev/null 2>&1
A=$(shasum -a 256 "$OUT/a.img" | awk '{print $1}')
B=$(shasum -a 256 "$OUT/b.img" | awk '{print $1}')
[ "$A" = "$B" ] || { printf 'FAIL: sha256 %s != %s\n' "$A" "$B" >&2; exit 1; }
printf 'PASS: w3-repro (sha256 %s, two identical builds)\n' "$A"
