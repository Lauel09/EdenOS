#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C317-probe
GOLDEN=/usr/local/share/C317/C317-probe.host.txt
OUT=${TMPDIR:-/tmp}/C317-probe.out
ERR=${TMPDIR:-/tmp}/C317-probe.err
TZ=UTC0 "$BIN" > "$OUT" 2> "$ERR"
RC=$?
echo "C317-RUN rc=$RC lines=$(wc -l < "$OUT" | tr -d ' ')"
if [ "$RC" -ne 0 ]; then
    tail -5 "$OUT"
    tail -5 "$ERR"
fi
TZ=UTC0 "$BIN" --check "$GOLDEN"
exit $?
