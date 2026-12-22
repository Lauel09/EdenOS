#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f56.$$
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
if [ -x /usr/local/bin/F53-cf-classes ]; then
    check F53-cf-classes /usr/local/share/F53/F53-cf-classes.host.txt \
        /usr/local/bin/F53-cf-classes /usr/local/share/F53/F53-classes.txt
fi
if [ -x /usr/local/bin/F53-kcf ]; then
    check F53-kcf /usr/local/share/F53/F53-kcf.host.txt \
        /usr/local/bin/F53-kcf /usr/local/share/F53/F53-kcf.txt
fi
if [ -x /usr/local/bin/F40-gate ]; then
    if ! /usr/local/bin/F40-gate; then
        echo "F40-gate FAIL"
        fail=1
    fi
fi
check F56-cf-core /usr/local/share/F56/F56-cf-core.host.txt /usr/local/bin/F56-cf-core
check F56-cf-data /usr/local/share/F56/F56-cf-data.host.txt /usr/local/bin/F56-cf-data
if [ $fail -eq 0 ]; then
    echo "F56-GATE PASS"
else
    echo "F56-GATE FAIL"
fi
rm -f "$out"
