#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F142-misc.$$
/usr/local/bin/F142-misc > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F142-misc FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f142/F142-misc.host.txt "$out"; then
    echo "F142-MISC PASS"
    rm -f "$out"
    exit 0
fi
echo "F142-MISC FAIL"
rm -f "$out"
exit 1
