#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B48-guest.txt
DIFF=/tmp/B48-guest.diff
export HOME=/tmp
/usr/local/bin/B48-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B48/B48-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B48-CHECK PASS"
else
	echo "B48-CHECK FAIL"
	head -n 120 "$DIFF"
fi
