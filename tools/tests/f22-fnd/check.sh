#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Differential check: run the F22 probe and diff against the macOS host golden.
for b in F22-dbg2 F22-dbg3 F22-mini; do
    echo "=== $b ==="
    /usr/local/bin/$b 2>&1
    echo "=== $b rc=$? ==="
done
for sel in dates urls,dates filemanager,urls,dates strings,arrays,dictionaries,data,numbers,dates strings,arrays,dictionaries,data,numbers,filemanager,urls,dates; do
    out=/tmp/f22-sel.$$
    /usr/local/bin/F22-values2 "$sel" > "$out" 2>&1
    rc=$?
    echo "SEL $sel rc=$rc lines=$(wc -l < "$out") last=[$(tail -n 1 "$out")]"
    [ $rc -ne 0 ] && tail -n 4 "$out"
    rm -f "$out"
done
raw=/tmp/f22-values.$$
out=/tmp/f22-values.$$.f
/usr/local/bin/F22-values > "$raw" 2>&1
# macOS sends the CF old-style plist parser warning to the unified log
# (os_log); ravynOS prints it on stderr.  Drop only that diagnostic line.
sed -E '/^[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]+ [^ ]+\[[0-9]+:[0-9]+\] CFPropertyListCreateFromXMLData\(\): Old-style plist parser:/d' "$raw" > "$out"
if command -v diff >/dev/null 2>&1 && diff -u /usr/local/share/F22/values.host.txt "$out"; then
    echo "F22-VALUES PASS"
else
    echo "F22-VALUES FAIL"
fi
rm -f "$raw" "$out"
