#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f42-meas.$$
/usr/local/bin/F42-measfmt -AppleLocale en_US -AppleLanguages '(en)' > "$out" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
    echo "F42-measfmt FAIL exit=$rc"
    tail -n 5 "$out"
    rm -f "$out"
    echo "F42-MEAS-GATE FAIL"
    exit 1
fi
if diff -u /usr/local/share/f42/F42-measfmt.host.txt "$out" > /tmp/f42-meas-diff.$$ 2>&1; then
    echo "F42-measfmt PASS"
    rm -f "$out" /tmp/f42-meas-diff.$$
    echo "F42-MEAS-GATE PASS"
else
    echo "F42-measfmt FAIL diff:"
    head -n 300 /tmp/f42-meas-diff.$$
    rm -f "$out" /tmp/f42-meas-diff.$$
    echo "F42-MEAS-GATE FAIL"
    exit 1
fi
