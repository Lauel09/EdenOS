#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f58.$$
fail=0
check() {
    name=$1
    golden=$2
    shift 2
    "$@" > "$out" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        echo "$name FAIL exit=$rc"
        tail -n 5 "$out"
        fail=1
    elif ! diff -u "$golden" "$out"; then
        echo "$name FAIL"
        fail=1
    else
        echo "$name PASS"
    fi
}
check F58-cf-private /usr/local/share/F58/F58-cf-private.host.txt /usr/local/bin/F58-cf-private
check F58-cf-urlconst /usr/local/share/F58/F58-cf-urlconst.host.txt /usr/local/bin/F58-cf-urlconst
if [ $fail -eq 0 ]; then
    echo "F58-GATE PASS"
else
    echo "F58-GATE FAIL"
fi
rm -f "$out"
