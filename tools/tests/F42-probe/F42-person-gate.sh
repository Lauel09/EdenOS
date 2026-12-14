#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f42-person.$$
/usr/local/bin/F42-person -AppleLocale en_US -AppleLanguages '(en)' > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F42-person FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F42-PERSON-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f42/F42-person.host.txt "$out" > /tmp/f42-person-diff.$$ 2>&1; then
    echo "F42-person PASS"
    rm -f "$out" /tmp/f42-person-diff.$$
    echo "F42-PERSON-GATE PASS"
else
    echo "F42-person FAIL diff:"
    head -n 300 /tmp/f42-person-diff.$$
    rm -f "$out" /tmp/f42-person-diff.$$
    echo "F42-PERSON-GATE FAIL"
    exit 1
fi
