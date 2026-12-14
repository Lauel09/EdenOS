#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
LANG=C
export LANG
for sel in datain filein memout bufout fileout delegate handlers bundle enumerator defaults; do
    out=/tmp/f30-sel.$$
    /usr/local/bin/F30-streams "$sel" > "$out" 2>&1
    rc=$?
    echo "SEL $sel rc=$rc lines=$(wc -l < "$out") last=[$(tail -n 1 "$out")]"
    [ $rc -ne 0 ] && tail -n 4 "$out"
    rm -f "$out"
done
raw=/tmp/f30-streams.$$
out=/tmp/f30-streams.$$.f
/usr/local/bin/F30-streams > "$raw" 2>&1
sed -E '/unable to locate NSUserDefaults.plist/d; /load of .* FAILED \[/d' "$raw" > "$out"
if command -v diff >/dev/null 2>&1 && diff -u /usr/local/share/F30/streams.host.txt "$out"; then
    echo "F30-STREAMS PASS"
else
    echo "F30-STREAMS FAIL"
fi
rm -f "$raw" "$out"
