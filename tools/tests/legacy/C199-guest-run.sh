#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C199-probe
GOLDEN=/usr/local/share/C199-probe.host.txt
OUT=${TMPDIR:-/tmp}/C199-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C199-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C199-DIFF pass=$(grep -cE '^C1[0-9][0-9] ' "$OUT")"
    exit 0
fi
echo "C199-DIFF fail"
diff "$GOLDEN" "$OUT" | head -40
exit 1
