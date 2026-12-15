#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -L "$ROOT/out" ] || [ -d "$ROOT/out" ]; then
    OUT=${OUT:-"$ROOT/out/C169"}
else
    OUT=${OUT:-"$ROOT/../../out/C169"}
fi
W="${TMPDIR:-/tmp}/c169host.$$"
mkdir -p "$OUT" "$W"
trap 'rm -rf "$W"' EXIT INT TERM
PROBE="$W/C169-probe-host"
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -Wno-nonnull -Wno-incompatible-pointer-types-discards-qualifiers -o "$PROBE" "$ROOT/tools/tests/C169-probe.c"
TZ=UTC0 "$PROBE" > "$W/run1.txt" 2>&1 || { echo "C169 host-run: probe failed"; cat "$W/run1.txt"; exit 1; }
TZ=UTC0 "$PROBE" > "$W/run2.txt" 2>&1 || { echo "C169 host-run: probe failed (second run)"; cat "$W/run2.txt"; exit 1; }
cmp -s "$W/run1.txt" "$W/run2.txt" || {
    echo "C169 host-run: FAIL not deterministic"; diff "$W/run1.txt" "$W/run2.txt" | head; exit 1; }
grep -q '^C169-END cases=' "$W/run1.txt" || {
    echo "C169 host-run: FAIL no end marker"; tail -3 "$W/run1.txt"; exit 1; }
cp "$W/run1.txt" "$OUT/survey-host.txt"
grep -v '^C169I ' "$W/run1.txt" > "$ROOT/tools/tests/C169-probe.host.txt"
echo "C169 host-run: PASS $(grep '^C169-END' "$W/run1.txt") golden=$(grep -c '^C169 ' "$ROOT/tools/tests/C169-probe.host.txt") info=$(grep -c '^C169I ' "$W/run1.txt")"
