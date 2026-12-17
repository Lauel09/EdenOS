#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
out=/tmp/f171.out
err=/tmp/f171.err
/usr/local/bin/fontprobe > "$out" 2> "$err"
echo $? > /tmp/f171.rc
if [ "$1" = map ]; then
    grep '^FONT ' "$out"
    exit 0
fi
cat "$out"
if [ -s "$err" ]; then
    echo "STDERR-BEGIN"
    cat "$err"
    echo "STDERR-END"
fi
rc=$(cat /tmp/f171.rc 2>/dev/null || echo 1)
pass=$(grep -c '^CHECK .* PASS' "$out")
fail=$(grep -c '^CHECK .* FAIL' "$out")
png=$(grep -c '^PNG .* ok=1' "$out")
warn=$(cat "$out" "$err" | grep -c 'O2Font')
echo "F171-RUN rc=$rc checks-pass=$pass checks-fail=$fail png-ok=$png font-warnings=$warn"
