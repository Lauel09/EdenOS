#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B29-guest.txt
DIFF=/tmp/B29-guest.diff
/usr/local/bin/B29-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B29/B29-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B29-CHECK PASS"
else
	echo "B29-CHECK FAIL"
	head -n 80 "$DIFF"
fi
