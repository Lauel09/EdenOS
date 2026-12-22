#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C33 guest runner: start the XPC service listener, drive the client,
# stop the listener. Prints the client's C33 lines and the final marker.
NAME=com.eden.c33probe.$$
SLOG=/tmp/c33-server.log
CLOG=/tmp/c33-client.log
: > "$SLOG"
/usr/local/bin/C33-xproc server "$NAME" > "$SLOG" 2>&1 &
SPID=$!
i=0
while ! grep -q 'C33 server-ready' "$SLOG" 2>/dev/null; do
    i=$((i + 1))
    if [ "$i" -ge 100 ]; then
        echo "C33 server-start-FAIL"
        cat "$SLOG"
        kill "$SPID" 2>/dev/null
        exit 1
    fi
    sleep 0.1
done
: > "$CLOG"
/usr/local/bin/C33-xproc client "$NAME" > "$CLOG" 2>&1 &
CPID=$!
n=0
while kill -0 "$CPID" 2>/dev/null; do
    n=$((n + 1))
    if [ "$n" -ge 1800 ]; then
        echo "C33 client-timeout"
        kill -9 "$CPID" 2>/dev/null
        break
    fi
    sleep 0.1
done
wait "$CPID"
RC=$?
cat "$CLOG"
kill "$SPID" 2>/dev/null
wait "$SPID" 2>/dev/null
echo "C33 server-log:"
cat "$SLOG"
exit "$RC"
