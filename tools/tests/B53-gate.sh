#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B53-guest.txt
DIFF=/tmp/B53-guest.diff
export HOME=/tmp
/usr/local/bin/B53-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B53/B53-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B53-CHECK PASS"
else
	echo "B53-CHECK FAIL"
	head -n 120 "$DIFF"
fi
