#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B30-guest.txt
DIFF=/tmp/B30-guest.diff
export HOME=/tmp
rm -f /tmp/B30kcA.keychain-db /tmp/B30kcB.keychain-db
/usr/local/bin/B30-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B30/B30-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B30-CHECK PASS"
else
	echo "B30-CHECK FAIL"
	head -n 120 "$DIFF"
fi
