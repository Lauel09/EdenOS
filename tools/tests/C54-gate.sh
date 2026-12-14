#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C54 gate (guest side): run the C54 probe and diff its output against the
# macOS host golden shipped beside it. C54x lines are tracked expected
# differences and are filtered from both sides.
GOLD=/usr/local/share/C54/C54-dispatch.host.txt
PROBE=/usr/local/bin/C54-dispatch
OUT=${TMPDIR:-/tmp}/C54-gate.out
if [ ! -x "$PROBE" ] || [ ! -f "$GOLD" ]; then
    echo "C54-GATE FAIL missing probe or golden"
    exit 1
fi
"$PROBE" > "$OUT" 2>&1
grep -v '^C54x ' "$OUT" > "$OUT.guest" 2>/dev/null || : > "$OUT.guest"
grep -v '^C54x ' "$GOLD" > "$OUT.gold" 2>/dev/null || : > "$OUT.gold"
if diff -u "$OUT.gold" "$OUT.guest" > "$OUT.diff" 2>&1; then
    echo "C54-GATE PASS"
else
    echo "C54-GATE FAIL"
    head -40 "$OUT.diff"
fi
