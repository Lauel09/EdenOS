#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B31-guest.txt
DIFF=/tmp/B31-guest.diff
export HOME=/tmp
/usr/local/bin/B31-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B31/B31-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B31-CHECK PASS"
else
	echo "B31-CHECK FAIL"
	head -n 120 "$DIFF"
fi
