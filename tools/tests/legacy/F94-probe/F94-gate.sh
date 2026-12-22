#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/F94-probe.$$
/usr/local/bin/F94-probe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F94-probe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f94/F94-probe.host.txt "$out"; then
    echo "F94-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F94-GATE FAIL"
rm -f "$out"
exit 1
