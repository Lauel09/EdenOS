#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
OUT=${TMPDIR:-/tmp}/C57-gate.out
fail=0
for name in C57-crt C57-config; do
    GOLD=/usr/local/share/C57/$name.host.txt
    PROBE=/usr/local/bin/$name
    if [ ! -x "$PROBE" ] || [ ! -f "$GOLD" ]; then
        echo "C57-GATE FAIL $name missing probe or golden"
        fail=1
        continue
    fi
    "$PROBE" > "$OUT.$name" 2>&1
    grep -v '^C57x ' "$OUT.$name" > "$OUT.$name.guest" 2>/dev/null || : > "$OUT.$name.guest"
    grep -v '^C57x ' "$GOLD" > "$OUT.$name.gold" 2>/dev/null || : > "$OUT.$name.gold"
    if diff -u "$OUT.$name.gold" "$OUT.$name.guest" > "$OUT.$name.diff" 2>&1; then
        echo "C57-GATE $name ok"
    else
        echo "C57-GATE $name FAIL"
        head -40 "$OUT.$name.diff"
        fail=1
    fi
done
if [ "$fail" = 0 ]; then
    echo "C57-GATE PASS"
else
    echo "C57-GATE FAIL"
    exit 1
fi
