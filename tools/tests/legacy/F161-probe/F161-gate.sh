#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F161-survey.$$
/usr/local/bin/F161-survey -AppleLocale en_US > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F161-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if ! diff -u /usr/local/share/f161/F161-survey.host.txt "$out"; then
    echo "F161-GATE FAIL"
    rm -f "$out"
    exit 1
fi
rm -f "$out"
if [ -x /usr/local/bin/F159-survey ]; then
    rout=/tmp/F159-survey.$$
    if ! /usr/local/bin/F159-survey -AppleLocale en_US > "$rout" 2>&1; then
        echo "F159-GATE FAIL exit"
        head -n 80 "$rout"
        rm -f "$rout"
        exit 1
    fi
    if ! diff -u /usr/local/share/f159/F159-survey.host.txt "$rout"; then
        echo "F159-REGRESSION FAIL"
        rm -f "$rout"
        exit 1
    fi
    rm -f "$rout"
    echo "F159-REGRESSION PASS"
fi
echo "F161-GATE PASS"
exit 0
