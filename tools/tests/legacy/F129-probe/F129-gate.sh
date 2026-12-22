#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F129-probe.$$
/usr/local/bin/F129-probe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F129-probe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f129/F129-probe.host.txt "$out"; then
    echo "F129-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F129-GATE FAIL"
rm -f "$out"
exit 1
