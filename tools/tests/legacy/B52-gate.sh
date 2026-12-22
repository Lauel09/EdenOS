#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B52-guest.txt
DIFF=/tmp/B52-guest.diff
export HOME=/tmp
/usr/local/bin/B52-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B52/B52-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B52-CHECK PASS"
else
	echo "B52-CHECK FAIL"
	head -n 120 "$DIFF"
fi
