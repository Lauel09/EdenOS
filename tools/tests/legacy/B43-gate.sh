#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
PROBE=${B43_PROBE:-/usr/local/bin/B43-probe}
GOLDEN=${B43_GOLDEN:-/usr/local/share/B43/B43-probe.host.txt}
OUT=${B43_OUT:-/tmp/B43-probe}
if [ ! -x "$PROBE" ] || [ ! -f "$GOLDEN" ]; then
	echo "B43-GATE FAIL probe-or-golden-missing probe=$PROBE golden=$GOLDEN"
	exit 1
fi
"$PROBE" > "$OUT.out" 2> "$OUT.err"
rc=$?
grep -v '^B43-INFO ' "$GOLDEN" > "$OUT.golden"
grep -v '^B43-INFO ' "$OUT.out" > "$OUT.parity"
diff -u "$OUT.golden" "$OUT.parity" > "$OUT.diff"
drc=$?
if [ "$rc" -eq 0 ] && [ "$drc" -eq 0 ]; then
	echo "B43-GATE PASS"
	exit 0
fi
echo "B43-GATE FAIL probe-rc=$rc diff-rc=$drc lines=$(grep -c . "$OUT.out")"
head -80 "$OUT.diff"
cat "$OUT.out"
head -20 "$OUT.err"
exit 1
