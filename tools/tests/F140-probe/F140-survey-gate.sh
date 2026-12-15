#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F140-survey.$$
diffout=/tmp/F140-survey-diff.$$
/usr/local/bin/F140-survey > "$out" 2>&1
status=$?
if diff -u /usr/local/share/f140/F140-survey.host.txt "$out" > "$diffout"; then
    echo "F140-SURVEY PASS"
else
    echo "F140-SURVEY DIFF status=$status"
    head -n 400 "$diffout"
fi
rm -f "$out" "$diffout"
exit 0
