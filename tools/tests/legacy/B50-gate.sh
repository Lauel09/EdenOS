#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B50-guest.txt
DIFF=/tmp/B50-guest.diff
export HOME=/tmp
/usr/local/bin/B50-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B50/B50-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B50-CHECK PASS"
else
	echo "B50-CHECK FAIL"
	head -n 120 "$DIFF"
fi
