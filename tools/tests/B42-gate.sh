#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
PROBE=${B42_PROBE:-/usr/local/bin/B42-probe}
GOLDEN=${B42_GOLDEN:-/usr/local/share/B42/B42-probe.host.txt}
OUT=${B42_OUT:-/tmp/B42-probe}
if [ ! -x "$PROBE" ] || [ ! -f "$GOLDEN" ]; then
	echo "B42-GATE FAIL probe-or-golden-missing probe=$PROBE golden=$GOLDEN"
	exit 1
fi
"$PROBE" > "$OUT.out" 2> "$OUT.err"
rc=$?
grep -v '^B42-INFO ' "$GOLDEN" > "$OUT.golden"
grep -v '^B42-INFO ' "$OUT.out" > "$OUT.parity"
diff -u "$OUT.golden" "$OUT.parity" > "$OUT.diff"
drc=$?
if [ "$rc" -eq 0 ] && [ "$drc" -eq 0 ]; then
	echo "B42-GATE PASS"
	exit 0
fi
echo "B42-GATE FAIL probe-rc=$rc diff-rc=$drc lines=$(grep -c . "$OUT.out")"
head -80 "$OUT.diff"
cat "$OUT.out"
head -20 "$OUT.err"
exit 1
