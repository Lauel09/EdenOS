#!/bin/bash
# Generate EC P-384 / P-521 vectors with Apple CommonCrypto on the host Mac.
# The generator is a host probe (no Apple source/files); its output is a C
# header consumed by D4-ec-probe.c.  Run on the host only.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT=${1:-$HERE/D4-ec-big-keys.h}
clang -w -O1 "$HERE/D4-ec-big-mkkeys.c" -o "$OUT.gen" || {
    echo "D4-ec-big-mkkeys: FAIL generator compile"; exit 1; }
"$OUT.gen" > "$OUT" || {
    echo "D4-ec-big-mkkeys: FAIL generator run"; exit 1; }
rm -f "$OUT.gen"
echo "wrote $OUT"
