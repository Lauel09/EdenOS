#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
PROBE=${C82_PROBE:-/usr/local/bin/C82-netprobe}
GOLDEN=${C82_GOLDEN:-/usr/local/share/C82/C82-netprobe.host.txt}
OUT=${C82_OUT:-/tmp/C82-netprobe}
if [ ! -x "$PROBE" ] || [ ! -f "$GOLDEN" ]; then
	echo "C82-GATE FAIL probe-or-golden-missing probe=$PROBE golden=$GOLDEN"
	exit 1
fi
"$PROBE" > "$OUT.out" 2> "$OUT.err"
rc=$?
grep -v '^C82-INFO ' "$GOLDEN" > "$OUT.golden"
grep -v '^C82-INFO ' "$OUT.out" > "$OUT.parity"
if [ "$rc" -eq 0 ] && diff -u "$OUT.golden" "$OUT.parity" > "$OUT.diff"; then
	echo "C82-GATE PASS"
	exit 0
fi
echo "C82-GATE FAIL probe-rc=$rc lines=$(grep -c . "$OUT.out")"
head -60 "$OUT.diff"
exit 1
