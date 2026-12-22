#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F166-survey.$$
/usr/local/bin/F166-survey -AppleLocale en_US > "$out" 2>/dev/null
status=$?
if [ $status -ne 0 ]; then
    echo "F166-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if ! diff -u /usr/local/share/f166/F166-survey.host.txt "$out"; then
    echo "F166-GATE FAIL"
    rm -f "$out"
    exit 1
fi
rm -f "$out"
for prev in F163 F161; do
    if [ -x /usr/local/bin/$prev-survey ]; then
        pout=/tmp/$prev-survey.$$
        if ! /usr/local/bin/$prev-survey -AppleLocale en_US > "$pout" 2>&1; then
            echo "$prev-GATE FAIL exit"
            head -n 80 "$pout"
            rm -f "$pout"
            exit 1
        fi
        if ! diff -u /usr/local/share/$(echo $prev | tr 'A-Z' 'a-z')/$prev-survey.host.txt "$pout"; then
            echo "$prev-REGRESSION FAIL"
            rm -f "$pout"
            exit 1
        fi
        rm -f "$pout"
        echo "$prev-REGRESSION PASS"
    fi
done
echo "F166-GATE PASS"
exit 0
