#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C144-probe
GOLDEN=/usr/local/share/C144-probe.host.txt
OUT=${TMPDIR:-/tmp}/C144-probe.out
"$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C144-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C144-DIFF pass=$(grep -c '^C144 ' "$OUT")"
    exit 0
fi
echo "C144-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
