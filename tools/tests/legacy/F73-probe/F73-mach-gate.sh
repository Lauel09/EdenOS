#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/F73-machprobe.$$
/usr/local/bin/F73-machprobe > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F73-machprobe FAIL exit=$status"
    head -n 60 "$out"
    rm -f "$out"
    exit 1
fi
grep -v "NSSocketPort_posix init" "$out" > "$out.filtered"
if diff -u /usr/local/share/f73/F73-machprobe.host.txt "$out.filtered"; then
    echo "F73-MACH-GATE PASS"
    rm -f "$out" "$out.filtered"
    exit 0
fi
echo "F73-MACH-GATE FAIL"
rm -f "$out" "$out.filtered"
exit 1
