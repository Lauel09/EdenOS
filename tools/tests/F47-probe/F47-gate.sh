#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f47-ae.$$
/usr/local/bin/F47-aedesc > "$out" 2>&1 &
pid=$!
n=0
while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 20 ]; do
    sleep 1
    n=$((n+1))
done
if kill -0 "$pid" 2>/dev/null; then
    kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    echo "F47-aedesc TIMEOUT after 20s; partial output:"
    head -n 40 "$out"
    rm -f "$out"
    echo "F47-GATE FAIL"
    exit 1
fi
wait "$pid"
rc=$?
if [ $rc -ne 0 ]; then
    echo "F47-aedesc FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F47-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f47/F47-aedesc.host.txt "$out" > /tmp/f47-ae-diff.$$ 2>&1; then
    echo "F47-aedesc PASS"
    rm -f "$out" /tmp/f47-ae-diff.$$
    echo "F47-GATE PASS"
else
    echo "F47-aedesc FAIL diff:"
    head -n 300 /tmp/f47-ae-diff.$$
    rm -f "$out" /tmp/f47-ae-diff.$$
    echo "F47-GATE FAIL"
    exit 1
fi
