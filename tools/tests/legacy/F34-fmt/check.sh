#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
LANG=C
export LANG
for sel in num numparse date interval byte iso; do
    out=/tmp/f34-sel.$$
    /usr/local/bin/F34-fmt "$sel" > "$out" 2>&1
    rc=$?
    echo "SEL $sel rc=$rc lines=$(wc -l < "$out") last=[$(tail -n 1 "$out")]"
    [ $rc -ne 0 ] && tail -n 4 "$out"
    rm -f "$out"
done
raw=/tmp/f34-fmt.$$
out=/tmp/f34-fmt.$$.f
/usr/local/bin/F34-fmt > "$raw" 2>&1
sed -E '/unable to locate NSUserDefaults.plist/d; /load of .* FAILED \[/d' "$raw" > "$out"
if command -v diff >/dev/null 2>&1 && diff -u /usr/local/share/F34/formatters.host.txt "$out"; then
    echo "F34-FMT PASS"
else
    echo "F34-FMT FAIL"
fi
rm -f "$raw" "$out"
