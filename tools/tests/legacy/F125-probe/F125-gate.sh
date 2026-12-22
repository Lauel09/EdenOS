#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F125-probe.$$
/usr/local/bin/F125-probe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F125-probe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f125/F125-probe.host.txt "$out"; then
    echo "F125-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F125-GATE FAIL"
rm -f "$out"
exit 1
