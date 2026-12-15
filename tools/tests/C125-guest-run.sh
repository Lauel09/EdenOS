#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C125-probe
GOLDEN=/usr/local/share/C125-probe.host.txt
OUT=${TMPDIR:-/tmp}/C125-probe.out
"$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C125-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C125-DIFF pass=$(grep -c '^CASE ' "$OUT")"
    exit 0
fi
echo "C125-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
