#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F167-survey.$$
golden=/tmp/F167-golden.$$
/usr/local/bin/F167-survey -AppleLocale en_US > "$out" 2>/dev/null
status=$?
if [ $status -ne 0 ]; then
    echo "F167-survey FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
awk '/^== coord1$/{skip=1} /^== /{if($0!="== coord1")skip=0} !skip' /usr/local/share/f167/F167-survey.host.txt > "$golden"
awk '/^== coord1$/{skip=1} /^== /{if($0!="== coord1")skip=0} !skip' "$out" > "$out.f"
if ! diff -u "$golden" "$out.f"; then
    echo "F167-GATE FAIL"
    rm -f "$out" "$out.f" "$golden"
    exit 1
fi
rm -f "$out" "$out.f" "$golden"
for prev in F166 F163; do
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
echo "F167-GATE PASS"
exit 0
