#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B45-guest.txt
DIFF=/tmp/B45-guest.diff
export HOME=/tmp
export B45_TRUST_RW=1
/usr/local/bin/B45-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B45/B45-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B45-CHECK PASS"
else
	echo "B45-CHECK FAIL"
	head -n 120 "$DIFF"
fi
