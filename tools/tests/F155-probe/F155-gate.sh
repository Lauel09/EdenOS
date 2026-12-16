#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F155-survey.$$
/usr/local/bin/F155-survey -AppleLocale en_US > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F155-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if ! diff -u /usr/local/share/f155/F155-survey.host.txt "$out"; then
    echo "F155-GATE FAIL"
    rm -f "$out"
    exit 1
fi
rm -f "$out"
for reg in F152 F150; do
    rout=/tmp/$reg-survey.$$
    lower=$(printf '%s' "$reg" | tr 'A-Z' 'a-z')
    if ! /usr/local/bin/$reg-survey -AppleLocale en_US > "$rout" 2>&1; then
        echo "$reg-GATE FAIL exit"
        head -n 80 "$rout"
        rm -f "$rout"
        exit 1
    fi
    if ! diff -u /usr/local/share/$lower/$reg-survey.host.txt "$rout"; then
        echo "$reg-REGRESSION FAIL"
        rm -f "$rout"
        exit 1
    fi
    rm -f "$rout"
    echo "$reg-REGRESSION PASS"
done
echo "F155-GATE PASS"
exit 0
