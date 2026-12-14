#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f53.$$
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
check F53-cf-classes /usr/local/share/F53/F53-cf-classes.host.txt \
    /usr/local/bin/F53-cf-classes /usr/local/share/F53/F53-classes.txt
check F53-kcf /usr/local/share/F53/F53-kcf.host.txt \
    /usr/local/bin/F53-kcf /usr/local/share/F53/F53-kcf.txt
if [ $fail -eq 0 ]; then
    echo "F53-GATE PASS"
else
    echo "F53-GATE FAIL"
fi
rm -f "$out"
