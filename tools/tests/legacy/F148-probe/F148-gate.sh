#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F148-survey.$$
/usr/local/bin/F148-survey -AppleLocale en_US > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F148-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f148/F148-survey.host.txt "$out"; then
    echo "F148-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F148-GATE FAIL"
rm -f "$out"
exit 1
