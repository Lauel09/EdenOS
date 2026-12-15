#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/F88-machprobe.$$
/usr/local/bin/F88-machprobe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F88-machprobe FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f88/F88-machprobe.host.txt "$out"; then
    echo "F88-MACH-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F88-MACH-GATE FAIL"
rm -f "$out"
exit 1
