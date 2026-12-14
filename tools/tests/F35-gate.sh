#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
out=/tmp/f35.$$
/usr/local/bin/F35-cf-dates > "$out.raw" 2>&1
rc=$?
sed -E '/Attempt to load executable/d; /EDEN-UNIMPL/d' "$out.raw" > "$out"
if [ $rc -ne 0 ]; then
    echo "F35-cf-dates FAIL exit=$rc"
    tail -n 5 "$out"
    echo "F35-GATE FAIL"
elif diff -u /usr/local/share/f35/F35-cf-dates.host.txt "$out" > /tmp/f35-diff.$$ 2>&1; then
    echo "F35-cf-dates PASS"
    echo "F35-GATE PASS"
else
    echo "F35-cf-dates FAIL diff:"
    head -n 40 /tmp/f35-diff.$$
    echo "F35-GATE FAIL"
fi
rm -f "$out" "$out.raw" /tmp/f35-diff.$$
