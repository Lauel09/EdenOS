#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
GOLD=/usr/local/share/C80/C80-probe.host.txt
PROBE=/usr/local/bin/C80-probe
OUT=${TMPDIR:-/tmp}/C80-gate.out
if [ ! -x "$PROBE" ] || [ ! -f "$GOLD" ]; then
    echo "C80-GATE FAIL missing probe or golden"
    exit 1
fi
"$PROBE" > "$OUT" 2>&1
rc=0
if ! grep -q '^C80 zero_supp_all PASS$' "$OUT"; then
    echo "C80-GATE FAIL zero_supp_all"
    grep '^C80x zero_supp' "$OUT"
    rc=1
fi
grep -v '^C80x ' "$OUT" | grep -v '^C80 zero_supp_all ' > "$OUT.guest" 2>/dev/null
grep -v '^C80x ' "$GOLD" | grep -v '^C80 zero_supp_all ' > "$OUT.gold" 2>/dev/null
if diff -u "$OUT.gold" "$OUT.guest" > "$OUT.diff" 2>&1; then
    :
else
    echo "C80-GATE FAIL diff"
    head -40 "$OUT.diff"
    rc=1
fi
for u in root daemon; do
    if id "$u" 2>&1 | grep -q 'failed to retrieve group list'; then
        echo "C80-GATE FAIL id $u warns"
        rc=1
    fi
    n=$(id -G "$u" 2>/dev/null | wc -w | tr -d ' ')
    [ "${n:-0}" -ge 1 ] || { echo "C80-GATE FAIL id -G $u empty"; rc=1; }
    n=$(groups "$u" 2>/dev/null | wc -w | tr -d ' ')
    [ "${n:-0}" -ge 1 ] || { echo "C80-GATE FAIL groups $u empty"; rc=1; }
done
[ $rc -eq 0 ] && echo "C80-GATE PASS"
exit $rc
