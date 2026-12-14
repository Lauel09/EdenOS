#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f49.$$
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
check F49-cf-reexports /usr/local/share/F49/F49-cf-reexports.host.txt \
    /usr/local/bin/F49-cf-reexports /usr/local/share/F49/reexports.txt
check F49-cf-private-keys /usr/local/share/F49/F49-cf-private-keys.host.txt \
    /usr/local/bin/F49-cf-private-keys
if [ $fail -eq 0 ]; then
    echo "F49-GATE PASS"
else
    echo "F49-GATE FAIL"
fi
rm -f "$out"
