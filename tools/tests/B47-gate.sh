#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B47-guest.txt
DIFF=/tmp/B47-guest.diff
export HOME=/tmp
/usr/local/bin/B47-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B47/B47-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B47-CHECK PASS"
else
	echo "B47-CHECK FAIL"
	head -n 120 "$DIFF"
fi
