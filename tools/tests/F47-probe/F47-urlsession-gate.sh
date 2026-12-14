#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f47-url.$$
blocklog=/tmp/f47-urlblocks.$$
rm -f "$blocklog"
F47_BLOCKDEBUG=$blocklog /usr/local/bin/F47-urlsession > "$out" 2>&1 &
pid=$!
n=0
while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 60 ]; do
    sleep 1
    n=$((n+1))
done
if kill -0 "$pid" 2>/dev/null; then
    kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    echo "F47-urlsession TIMEOUT after 60s; partial output:"
    tail -n 20 "$out"
    echo "block log:"
    cat "$blocklog" 2>/dev/null
    rm -f "$out" "$blocklog"
    echo "F47-URLSESSION-GATE FAIL"
    exit 1
fi
wait "$pid"
rc=$?
if [ $rc -ne 0 ]; then
    echo "F47-urlsession FAIL exit=$rc last=[$(tail -n 1 "$out")]"
    head -n 100 "$out"
    echo "block log:"
    cat "$blocklog" 2>/dev/null
    rm -f "$out" "$blocklog"
    echo "F47-URLSESSION-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f47/F47-urlsession.host.txt "$out" > /tmp/f47-url-diff.$$ 2>&1; then
    echo "F47-urlsession PASS"
    rm -f "$out" /tmp/f47-url-diff.$$ "$blocklog"
    echo "F47-URLSESSION-GATE PASS"
else
    echo "F47-urlsession FAIL diff: last=[$(tail -n 1 "$out")]"
    head -n 120 /tmp/f47-url-diff.$$
    echo "block log:"
    cat "$blocklog" 2>/dev/null
    rm -f "$out" /tmp/f47-url-diff.$$ "$blocklog"
    echo "F47-URLSESSION-GATE FAIL"
    exit 1
fi
