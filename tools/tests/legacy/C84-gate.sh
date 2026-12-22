#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
PROBE=${C84_PROBE:-/usr/local/bin/C84-lookupprobe}
GOLDEN=${C84_GOLDEN:-/usr/local/share/C84/C84-lookupprobe.host.txt}
OUT=${C84_OUT:-/tmp/C84-lookupprobe}
if [ ! -x "$PROBE" ] || [ ! -f "$GOLDEN" ]; then
	echo "C84-GATE FAIL probe-or-golden-missing probe=$PROBE golden=$GOLDEN"
	exit 1
fi
for f in services hosts protocols resolv.conf; do
	if [ -f "/usr/local/share/C84/$f" ]; then
		cp -f "/usr/local/share/C84/$f" "/etc/$f" 2>/dev/null || true
	fi
done
"$PROBE" > "$OUT.out" 2> "$OUT.err"
rc=$?
grep -v '^C84-INFO ' "$GOLDEN" > "$OUT.golden"
grep -v '^C84-INFO ' "$OUT.out" > "$OUT.parity"
diff -u "$OUT.golden" "$OUT.parity" > "$OUT.diff"
drc=$?
if [ "$rc" -eq 0 ] && [ "$drc" -eq 0 ]; then
	echo "C84-GATE PASS"
	exit 0
fi
echo "C84-GATE FAIL probe-rc=$rc diff-rc=$drc lines=$(grep -c . "$OUT.out")"
head -80 "$OUT.diff"
cat "$OUT.out"
head -20 "$OUT.err"
exit 1
