#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C76 gate (guest side): run the C76 probe and diff its output against the
# macOS host golden shipped beside it. C76x lines are tracked expected
# differences and are filtered from both sides.
GOLD=/usr/local/share/C76/C76-probe.host.txt
PROBE=/usr/local/bin/C76-probe
OUT=${TMPDIR:-/tmp}/C76-gate.out
if [ ! -x "$PROBE" ] || [ ! -f "$GOLD" ]; then
    echo "C76-GATE FAIL missing probe or golden"
    exit 1
fi
"$PROBE" > "$OUT" 2>&1
grep -v '^C76x ' "$OUT" > "$OUT.guest" 2>/dev/null || : > "$OUT.guest"
grep -v '^C76x ' "$GOLD" > "$OUT.gold" 2>/dev/null || : > "$OUT.gold"
if diff -u "$OUT.gold" "$OUT.guest" > "$OUT.diff" 2>&1; then
    echo "C76-GATE PASS"
else
    echo "C76-GATE FAIL"
    head -40 "$OUT.diff"
fi
