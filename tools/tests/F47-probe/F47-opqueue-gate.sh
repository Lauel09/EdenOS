#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f47-opq.$$
F47_BLOCKDEBUG=1 /usr/local/bin/F47-opqueue > "$out" 2>&1 &
pid=$!
n=0
while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 60 ]; do
    sleep 1
    n=$((n+1))
done
if kill -0 "$pid" 2>/dev/null; then
    kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    echo "F47-opqueue TIMEOUT after 60s; partial output:"
    head -n 100 "$out"
    rm -f "$out"
    echo "F47-OPQUEUE-GATE FAIL"
    exit 1
fi
wait "$pid"
rc=$?
if [ $rc -ne 0 ]; then
    echo "F47-opqueue FAIL exit=$rc"
    head -n 100 "$out"
    rm -f "$out"
    echo "F47-OPQUEUE-GATE FAIL"
    exit 1
fi
if grep -q '^step5$' "$out" && grep -q '^after pool$' "$out"; then
    echo "F47-opqueue PASS"
    rm -f "$out"
    echo "F47-OPQUEUE-GATE PASS"
else
    echo "F47-opqueue FAIL output:"
    head -n 100 "$out"
    rm -f "$out"
    echo "F47-OPQUEUE-GATE FAIL"
    exit 1
fi
