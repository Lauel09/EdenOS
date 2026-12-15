#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C186-probe
GOLDEN=/usr/local/share/C186-probe.host.txt
OUT=${TMPDIR:-/tmp}/C186-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C186-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C186-DIFF pass=$(grep -cE '^C18[26] ' "$OUT")"
    exit 0
fi
echo "C186-DIFF fail"
diff "$GOLDEN" "$OUT" | head -40
exit 1
