#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Differential check: run the F28 probe and diff against the macOS host golden.
umask 022
LANG=C
export LANG
F28_PROBE=hello
export F28_PROBE
for sel in filemanager filehandle processinfo bundle keyed task wrapper; do
    out=/tmp/f28-sel.$$
    /usr/local/bin/F28-files "$sel" > "$out" 2>&1
    rc=$?
    echo "SEL $sel rc=$rc lines=$(wc -l < "$out") last=[$(tail -n 1 "$out")]"
    [ $rc -ne 0 ] && tail -n 4 "$out"
    rm -f "$out"
done
raw=/tmp/f28-files.$$
out=/tmp/f28-files.$$.f
/usr/local/bin/F28-files > "$raw" 2>&1
# macOS routes NSLog to the unified log, ravynOS prints it on stderr.
sed -E '/load of .* FAILED \[/d' "$raw" > "$out"
if command -v diff >/dev/null 2>&1 && diff -u /usr/local/share/F28/files.host.txt "$out"; then
    echo "F28-FILES PASS"
else
    echo "F28-FILES FAIL"
fi
rm -f "$raw" "$out"
