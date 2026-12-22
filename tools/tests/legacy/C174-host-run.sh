#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C174: build the probe against the host SDK, run it twice and refresh the
# golden only when both runs agree and no case crashed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=${OUT:-"$ROOT/out/C174"}
W="${TMPDIR:-/tmp}/c174host.$$"
PROBE="$W/C174-probe-host"
mkdir -p "$OUT" "$W"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -o "$PROBE" "$ROOT/tools/tests/C174-probe.c"
TZ=UTC0 "$PROBE" > "$W/run1.txt" 2>&1 || { echo "C174 host-run: probe failed"; cat "$W/run1.txt"; exit 1; }
TZ=UTC0 "$PROBE" > "$W/run2.txt" 2>&1 || { echo "C174 host-run: probe failed (second run)"; cat "$W/run2.txt"; exit 1; }
cmp -s "$W/run1.txt" "$W/run2.txt" || {
    echo "C174 host-run: FAIL not deterministic"; diff "$W/run1.txt" "$W/run2.txt" | head; exit 1; }
grep -q '^C174-END cases=8$' "$W/run1.txt" || {
    echo "C174 host-run: FAIL no end marker"; tail -3 "$W/run1.txt"; exit 1; }
grep -q 'CRASH' "$W/run1.txt" && {
    echo "C174 host-run: FAIL child crashed"; grep 'CRASH' "$W/run1.txt"; exit 1; }
cp "$W/run1.txt" "$ROOT/tools/tests/C174-probe.host.txt"
echo "C174 host-run: PASS cases=8"
