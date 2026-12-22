#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f42-ordered.$$
/usr/local/bin/F42-ordered > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F42-ordered FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F42-ORDERED-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f42/F42-ordered.host.txt "$out" > /tmp/f42-ordered-diff.$$ 2>&1; then
    echo "F42-ordered PASS"
    rm -f "$out" /tmp/f42-ordered-diff.$$
    echo "F42-ORDERED-GATE PASS"
else
    echo "F42-ordered FAIL diff:"
    head -n 300 /tmp/f42-ordered-diff.$$
    rm -f "$out" /tmp/f42-ordered-diff.$$
    echo "F42-ORDERED-GATE FAIL"
    exit 1
fi
