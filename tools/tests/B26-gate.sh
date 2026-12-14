#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B26-guest.txt
DIFF=/tmp/B26-guest.diff
rm -f /tmp/B26-test.keychain-db
/usr/local/bin/B26-probe all /tmp/B26-test.keychain-db > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B26/B26-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B26-CHECK PASS"
else
	echo "B26-CHECK FAIL"
	head -n 80 "$DIFF"
fi
