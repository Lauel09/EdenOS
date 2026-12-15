#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B55-guest.txt
DIFF=/tmp/B55-guest.diff
export HOME=/tmp
/usr/local/bin/B55-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B55/B55-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B55-CHECK PASS"
else
	echo "B55-CHECK FAIL"
	head -n 120 "$DIFF"
fi
