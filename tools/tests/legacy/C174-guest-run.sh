#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C174-probe
GOLDEN=/usr/local/share/C174-probe.host.txt
OUT=${TMPDIR:-/tmp}/C174-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C174-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C174-DIFF pass=$(grep -c '^C174 ' "$OUT")"
    exit 0
fi
echo "C174-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
