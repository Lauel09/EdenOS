#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B28-guest.txt
DIFF=/tmp/B28-guest.diff
/usr/local/bin/B28-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B28/B28-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B28-CHECK PASS"
else
	echo "B28-CHECK FAIL"
	head -n 80 "$DIFF"
fi
