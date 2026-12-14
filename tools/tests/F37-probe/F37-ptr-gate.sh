#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f37-ptr.$$
/usr/local/bin/F37-ptr > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F37-ptr FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F37-PTR-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f37/F37-ptr.host.txt "$out" > /tmp/f37-ptr-diff.$$ 2>&1; then
    echo "F37-ptr PASS"
    rm -f "$out" /tmp/f37-ptr-diff.$$
    echo "F37-PTR-GATE PASS"
else
    echo "F37-ptr FAIL diff:"
    head -n 300 /tmp/f37-ptr-diff.$$
    rm -f "$out" /tmp/f37-ptr-diff.$$
    echo "F37-PTR-GATE FAIL"
    exit 1
fi
