#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -L "$ROOT/out" ] || [ -d "$ROOT/out" ]; then
    OUT=${OUT:-"$ROOT/out/C162"}
else
    OUT=${OUT:-"$ROOT/../../out/C162"}
fi
W="${TMPDIR:-/tmp}/c162host.$$"
PROBE="$W/C162-probe-host"
mkdir -p "$OUT" "$W"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -o "$PROBE" "$ROOT/tools/tests/C162-probe.c"
TZ=UTC0 "$PROBE" > "$W/run1.txt" 2>&1 || { echo "C162 host-run: probe failed"; cat "$W/run1.txt"; exit 1; }
TZ=UTC0 "$PROBE" > "$W/run2.txt" 2>&1 || { echo "C162 host-run: probe failed (second run)"; cat "$W/run2.txt"; exit 1; }
cmp -s "$W/run1.txt" "$W/run2.txt" || {
    echo "C162 host-run: FAIL not deterministic"; diff "$W/run1.txt" "$W/run2.txt" | head; exit 1; }
grep -q '^C162-END cases=39$' "$W/run1.txt" || {
    echo "C162 host-run: FAIL no end marker"; tail -3 "$W/run1.txt"; exit 1; }
grep -q 'CRASH' "$W/run1.txt" && {
    echo "C162 host-run: FAIL child crashed"; grep 'CRASH' "$W/run1.txt"; exit 1; }
cp "$W/run1.txt" "$ROOT/tools/tests/C162-probe.host.txt"
echo "C162 host-run: PASS cases=39"
