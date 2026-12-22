#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f47-rr.$$
/usr/local/bin/F47-blockrr > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F47-blockrr FAIL exit=$rc"
    head -n 40 "$out"
    rm -f "$out"
    echo "F47-BLOCKRR-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f47/F47-blockrr.host.txt "$out" > /tmp/f47-rr-diff.$$ 2>&1; then
    echo "F47-blockrr PASS"
    rm -f "$out" /tmp/f47-rr-diff.$$
    echo "F47-BLOCKRR-GATE PASS"
else
    echo "F47-blockrr FAIL diff:"
    head -n 40 /tmp/f47-rr-diff.$$
    rm -f "$out" /tmp/f47-rr-diff.$$
    echo "F47-BLOCKRR-GATE FAIL"
    exit 1
fi
