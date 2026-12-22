#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B35-guest.txt
DIFF=/tmp/B35-guest.diff
export HOME=/tmp
/usr/local/bin/B35-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B35/B35-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B35-CHECK PASS"
else
	echo "B35-CHECK FAIL"
	head -n 120 "$DIFF"
fi
