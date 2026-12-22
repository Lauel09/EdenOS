#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f42-fmt.$$
/usr/local/bin/F42-formatters -AppleLocale en_US -AppleLanguages '(en)' > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F42-formatters FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F42-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f42/F42-formatters.host.txt "$out" > /tmp/f42-diff.$$ 2>&1; then
    echo "F42-formatters PASS"
    rm -f "$out" /tmp/f42-diff.$$
    echo "F42-GATE PASS"
else
    echo "F42-formatters FAIL diff:"
    head -n 300 /tmp/f42-diff.$$
    rm -f "$out" /tmp/f42-diff.$$
    echo "F42-GATE FAIL"
    exit 1
fi
