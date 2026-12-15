#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
export LANG=en_IN.UTF-8
out=/tmp/F144-attrs.$$
/usr/local/bin/F144-attrs > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F144-attrs FAIL exit=$status"
    head -n 80 "$out"
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f144/F144-attrs.host.txt "$out"; then
    echo "F144-ATTRS PASS"
    rm -f "$out"
    exit 0
fi
echo "F144-ATTRS FAIL"
rm -f "$out"
exit 1
