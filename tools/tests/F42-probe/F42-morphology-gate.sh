#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f42-morphology.$$
/usr/local/bin/F42-morphology -AppleLocale en_US -AppleLanguages '(en)' > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F42-morphology FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F42-MORPHOLOGY-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f42/F42-morphology.host.txt "$out" > /tmp/f42-morphology-diff.$$ 2>&1; then
    echo "F42-morphology PASS"
    rm -f "$out" /tmp/f42-morphology-diff.$$
    echo "F42-MORPHOLOGY-GATE PASS"
else
    echo "F42-morphology FAIL diff:"
    head -n 300 /tmp/f42-morphology-diff.$$
    rm -f "$out" /tmp/f42-morphology-diff.$$
    echo "F42-MORPHOLOGY-GATE FAIL"
    exit 1
fi
