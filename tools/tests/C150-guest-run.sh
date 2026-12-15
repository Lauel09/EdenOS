#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C150-probe
GOLDEN=/usr/local/share/C150-probe.host.txt
OUT=${TMPDIR:-/tmp}/C150-probe.out
"$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C150-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C150-DIFF pass=$(grep -c '^C150 ' "$OUT")"
    exit 0
fi
echo "C150-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
