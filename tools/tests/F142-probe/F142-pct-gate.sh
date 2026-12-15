#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F142-pct.$$
/usr/local/bin/F142-pct > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F142-pct FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f142/F142-pct.host.txt "$out"; then
    echo "F142-PCT PASS"
    rm -f "$out"
    exit 0
fi
echo "F142-PCT FAIL"
rm -f "$out"
exit 1
