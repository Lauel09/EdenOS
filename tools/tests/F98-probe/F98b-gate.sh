#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F98b-probe.$$
/usr/local/bin/F98b-probe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F98b-probe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f98/F98b-probe.host.txt "$out"; then
    echo "F98b-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F98b-GATE FAIL"
rm -f "$out"
exit 1
