#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
fail=0
for p in url bundle; do
    out=/tmp/f32-$p.$$
    /usr/local/bin/F32-cf-$p > "$out.raw" 2>&1
    rc=$?
    sed -E '/Attempt to load executable/d' "$out.raw" > "$out"
    if [ $rc -ne 0 ]; then
        echo "F32-cf-$p FAIL exit=$rc"
        tail -n 5 "$out"
        fail=1
    elif diff -u /usr/local/share/f32/F32-cf-$p.host.txt "$out" > /tmp/f32-diff.$$ 2>&1; then
        echo "F32-cf-$p PASS"
    else
        echo "F32-cf-$p FAIL diff:"
        head -n 30 /tmp/f32-diff.$$
        fail=1
    fi
    rm -f "$out" "$out.raw" /tmp/f32-diff.$$
done
if [ $fail -eq 0 ]; then
    echo "F32-GATE PASS"
else
    echo "F32-GATE FAIL"
fi
