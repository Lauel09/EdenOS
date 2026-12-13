#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C40 guest runner: start the probe server on a unique service name, wait
# for its ready marker, run the client, then clean the server up.
set -u
NAME="com.eden.c40probe.$$"
LOG=${TMPDIR:-/tmp}/C40-server.$$.log
BIN=/usr/local/bin/C40-probe
i=0

"$BIN" server "$NAME" > "$LOG" 2>&1 &
SRV=$!
trap 'kill "$SRV" 2>/dev/null; rm -f "$LOG"' EXIT INT TERM
while ! grep -q 'C40 server-ready' "$LOG" 2>/dev/null; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "C40 server did not start"; cat "$LOG"; exit 1; }
    sleep 0.1
done
"$BIN" client "$NAME"
RC=$?
kill "$SRV" 2>/dev/null
wait "$SRV" 2>/dev/null
exit "$RC"
