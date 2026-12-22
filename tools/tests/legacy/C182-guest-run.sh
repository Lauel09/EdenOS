#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C182-probe
GOLDEN=/usr/local/share/C182-probe.host.txt
OUT=${TMPDIR:-/tmp}/C182-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C182-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C182-DIFF pass=$(grep -c '^C182 ' "$OUT")"
    exit 0
fi
echo "C182-DIFF fail"
diff "$GOLDEN" "$OUT" | head -30
exit 1
