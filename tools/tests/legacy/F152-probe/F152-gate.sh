#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F152-survey.$$
/usr/local/bin/F152-survey -AppleLocale en_US > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F152-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f152/F152-survey.host.txt "$out"; then
    echo "F152-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F152-GATE FAIL"
rm -f "$out"
exit 1
