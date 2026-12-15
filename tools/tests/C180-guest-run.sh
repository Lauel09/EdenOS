#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C180-probe
GOLDEN=/usr/local/share/C180-probe.host.txt
OUT=${TMPDIR:-/tmp}/C180-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C180-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C180-DIFF pass=$(grep -c '^C180 ' "$OUT")"
    exit 0
fi
echo "C180-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
