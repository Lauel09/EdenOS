#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F61 CF gate: the two F56 breadth probes against their host goldens.
# F56-gate is not used: its optional F40-gate check hangs on the current baseline.
out=/tmp/f61cf.$$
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
check F56-cf-core /usr/local/share/F56/F56-cf-core.host.txt /usr/local/bin/F56-cf-core
check F56-cf-data /usr/local/share/F56/F56-cf-data.host.txt /usr/local/bin/F56-cf-data
if [ $fail -eq 0 ]; then
    echo F61-CF-GATE PASS
else
    echo F61-CF-GATE FAIL
fi
rm -f "$out"
