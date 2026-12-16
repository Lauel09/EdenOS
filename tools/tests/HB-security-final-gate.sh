#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/HB-security-final-guest.txt
GOLD=/usr/local/share/HB-security-final/HB-security-final-probe.eden.txt
DIFF=/tmp/HB-security-final-guest.diff
export HOME=/tmp
export TMPDIR=/tmp
/usr/local/bin/HB-security-final-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u "$GOLD" "$OUT" > "$DIFF" 2>&1; then
	echo "HB-SECURITY-FINAL PASS"
else
	echo "HB-SECURITY-FINAL FAIL"
	grep -n 'child timeout\|child signal\|child exit' "$OUT.raw" | head -n 20
	head -n 120 "$DIFF"
fi
