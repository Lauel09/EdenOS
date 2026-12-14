#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f40.$$
fail=0
check() {
    name=$1
    bin=$2
    golden=$3
    "$bin" > "$out" 2>&1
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
check F40-cf-constants /usr/local/bin/F40-cf-constants /usr/local/share/F40/F40-cf-constants.host.txt
check F40-cf-bools /usr/local/bin/F40-cf-bools /usr/local/share/F40/F40-cf-bools.host.txt
check F40-cf-containers /usr/local/bin/F40-cf-containers /usr/local/share/F40/F40-cf-containers.host.txt
if [ $fail -eq 0 ]; then
    echo "F40-GATE PASS"
else
    echo "F40-GATE FAIL"
fi
rm -f "$out"
