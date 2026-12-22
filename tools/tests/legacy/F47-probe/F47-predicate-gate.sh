#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f47-pred.$$
/usr/local/bin/F47-predicate > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F47-predicate FAIL exit=$rc"
    head -n 40 "$out"
    rm -f "$out"
    echo "F47-PREDICATE-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f47/F47-predicate.host.txt "$out" > /tmp/f47-pred-diff.$$ 2>&1; then
    echo "F47-predicate PASS"
    rm -f "$out" /tmp/f47-pred-diff.$$
    echo "F47-PREDICATE-GATE PASS"
else
    echo "F47-predicate FAIL diff:"
    head -n 40 /tmp/f47-pred-diff.$$
    rm -f "$out" /tmp/f47-pred-diff.$$
    echo "F47-PREDICATE-GATE FAIL"
    exit 1
fi
