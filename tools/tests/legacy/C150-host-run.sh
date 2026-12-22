#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=${OUT:-"$ROOT/out/C150"}
W="${TMPDIR:-/tmp}/c150host.$$"
PROBE="$W/C150-probe-host"
mkdir -p "$OUT" "$W"
trap 'rm -rf "$W"' EXIT INT TERM
SDK=$(xcrun --sdk macosx --show-sdk-path)
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -o "$PROBE" "$ROOT/tools/tests/C150-probe.c" \
    -L"$SDK/usr/lib/system" -lxpc
"$PROBE" > "$W/run1.txt" 2>&1 || { echo "C150 host-run: probe failed"; cat "$W/run1.txt"; exit 1; }
"$PROBE" > "$W/run2.txt" 2>&1 || { echo "C150 host-run: probe failed (second run)"; cat "$W/run2.txt"; exit 1; }
cmp -s "$W/run1.txt" "$W/run2.txt" || {
    echo "C150 host-run: FAIL not deterministic"; diff "$W/run1.txt" "$W/run2.txt" | head; exit 1; }
grep -q '^C150-END cases=5$' "$W/run1.txt" || {
    echo "C150 host-run: FAIL no end marker"; tail -3 "$W/run1.txt"; exit 1; }
grep -q 'CRASH' "$W/run1.txt" && {
    echo "C150 host-run: FAIL child crashed"; grep 'CRASH' "$W/run1.txt"; exit 1; }
cp "$W/run1.txt" "$ROOT/tools/tests/C150-probe.host.txt"
echo "C150 host-run: PASS cases=5"
