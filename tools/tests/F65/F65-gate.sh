#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f65.$$
fail=0
check() {
    name=$1
    golden=$2
    shift 2
    "$@" > "$out" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        echo "$name FAIL exit=$rc"
        tail -n 10 "$out"
        fail=1
    elif ! diff -u "$golden" "$out"; then
        echo "$name FAIL"
        fail=1
    else
        echo "$name PASS"
    fi
}
check F65-urlprops /usr/local/share/F65/F65-urlprops.host.txt /usr/local/bin/F65-urlprops
if [ $fail -eq 0 ]; then
    echo "F65-GATE PASS"
else
    echo "F65-GATE FAIL"
fi
rm -f "$out"
