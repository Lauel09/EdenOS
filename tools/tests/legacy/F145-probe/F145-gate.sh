#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F145-iso.$$
/usr/local/bin/F145-iso > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F145-iso FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f145/F145-iso.host.txt "$out"; then
    echo "F145-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F145-GATE FAIL"
rm -f "$out"
exit 1
