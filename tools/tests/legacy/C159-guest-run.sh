#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C159-probe
GOLDEN=/usr/local/share/C159-probe.host.txt
OUT=${TMPDIR:-/tmp}/C159-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C159-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C159-DIFF pass=$(grep -c '^C159 ' "$OUT")"
    exit 0
fi
echo "C159-DIFF fail"
diff "$GOLDEN" "$OUT" | head -20
exit 1
