#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C322-probe
GOLDEN=/usr/local/share/C322/C322-probe.host.txt
OUT=${TMPDIR:-/tmp}/C322-probe.out
ERR=${TMPDIR:-/tmp}/C322-probe.err
TZ=UTC0 "$BIN" > "$OUT" 2> "$ERR"
RC=$?
echo "C322-RUN rc=$RC lines=$(wc -l < "$OUT" | tr -d ' ')"
if [ "$RC" -ne 0 ]; then
    tail -5 "$OUT"
    tail -5 "$ERR"
fi
TZ=UTC0 "$BIN" --check "$GOLDEN"
exit $?
