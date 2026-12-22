#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C162-probe
GOLDEN=/usr/local/share/C162-probe.host.txt
OUT=${TMPDIR:-/tmp}/C162-probe.out
ERR=${TMPDIR:-/tmp}/C162-probe.err
TZ=UTC0 "$BIN" > "$OUT" 2> "$ERR"
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C162-DIFF fail rc=$RC"
    tail -5 "$OUT"
    tail -5 "$ERR"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C162-DIFF pass=$(grep -c '^C162 ' "$OUT") stderr=$(wc -l < "$ERR" | tr -d ' ')"
    exit 0
fi
echo "C162-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
