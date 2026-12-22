#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F150-survey.$$
/usr/local/bin/F150-survey -AppleLocale en_US > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F150-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f150/F150-survey.host.txt "$out"; then
    echo "F150-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F150-GATE FAIL"
rm -f "$out"
exit 1
