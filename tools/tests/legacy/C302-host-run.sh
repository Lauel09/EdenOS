#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=${OUT:-"$ROOT/../../out/C302"}
W="${TMPDIR:-/tmp}/c282host.$$"
PROBE="$W/C302-probe-host"
mkdir -p "$OUT" "$W"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations -Wno-nonnull \
    -o "$PROBE" "$ROOT/tools/tests/C302-probe.c"
TZ=UTC0 "$PROBE" > "$W/run1.txt" 2> "$W/run1.err" || { echo "C302 host-run: probe failed"; cat "$W/run1.txt"; exit 1; }
TZ=UTC0 "$PROBE" > "$W/run2.txt" 2> "$W/run2.err" || { echo "C302 host-run: probe failed (second run)"; cat "$W/run2.txt"; exit 1; }
cmp -s "$W/run1.txt" "$W/run2.txt" || {
    echo "C302 host-run: FAIL not deterministic"; diff "$W/run1.txt" "$W/run2.txt" | head; exit 1; }
N=$(sed -n 's/^C290-END cases=//p' "$W/run1.txt")
[ -n "$N" ] || {
    echo "C302 host-run: FAIL no end marker"; tail -3 "$W/run1.txt"; exit 1; }
grep 'CRASH' "$W/run1.txt" && {
    echo "C302 host-run: FAIL child crashed"; exit 1; }
cp "$W/run1.txt" "$ROOT/tools/tests/C302-probe.host.txt"
echo "C302 host-run: PASS cases=$N"
