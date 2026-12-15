#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C169-probe
GOLDEN=/usr/local/share/C169-probe.host.txt
OUT=${TMPDIR:-/tmp}/C169-probe.out
ERR=${TMPDIR:-/tmp}/C169-probe.err
TZ=UTC0 "$BIN" > "$OUT" 2> "$ERR"
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C169-DIFF fail rc=$RC"
    tail -5 "$OUT"
    tail -5 "$ERR"
    exit 1
fi
grep -v '^C169I ' "$OUT" > "$OUT.match"
if cmp -s "$GOLDEN" "$OUT.match"; then
    echo "C169-DIFF pass=$(grep -c '^C169 ' "$OUT.match") stderr=$(wc -l < "$ERR" | tr -d ' ')"
    exit 0
fi
echo "C169-DIFF fail"
diff "$GOLDEN" "$OUT.match" | head -20
exit 1
