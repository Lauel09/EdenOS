#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f37-units.$$
/usr/local/bin/F37-units > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F37-units FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F37-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f37/F37-units.host.txt "$out" > /tmp/f37-diff.$$ 2>&1; then
    echo "F37-units PASS"
    rm -f "$out" /tmp/f37-diff.$$
    echo "F37-GATE PASS"
else
    echo "F37-units FAIL diff:"
    head -n 300 /tmp/f37-diff.$$
    rm -f "$out" /tmp/f37-diff.$$
    echo "F37-GATE FAIL"
    exit 1
fi
