#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F142-survey.$$
diffout=/tmp/F142-survey-diff.$$
/usr/local/bin/F142-survey > "$out" 2>&1
status=$?
if diff -u /usr/local/share/f140/F142-survey.host.txt "$out" > "$diffout"; then
    echo "F142-SURVEY PASS"
else
    echo "F142-SURVEY DIFF status=$status"
    head -n 400 "$diffout"
fi
rm -f "$out" "$diffout"
exit 0
