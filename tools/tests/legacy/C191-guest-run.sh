#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C191-probe
GOLDEN=/usr/local/share/C191-probe.host.txt
OUT=${TMPDIR:-/tmp}/C191-probe.out
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C191-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
if cmp -s "$GOLDEN" "$OUT"; then
    echo "C191-DIFF pass=$(grep -cE "^C1(82|86|91) " "$OUT")"
    exit 0
fi
echo "C191-DIFF fail"
diff "$GOLDEN" "$OUT" | head -40
exit 1
