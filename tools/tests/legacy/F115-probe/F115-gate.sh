#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/F115-probe.$$
/usr/local/bin/F115-probe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F115-probe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f115/F115-probe.host.txt "$out"; then
    echo "F115-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F115-GATE FAIL"
rm -f "$out"
exit 1
