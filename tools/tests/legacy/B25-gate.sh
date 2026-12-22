#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B25 guest gate: run the CommonCrypto differential probe and compare its
# output with the host golden.  PASS only on an empty diff.
GOLDEN=/usr/local/share/B25/B25-ccprobe.host.txt
T=${TMPDIR:-/tmp}
OUT=$T/B25.out
DIFF=$T/B25.diff
/usr/local/bin/B25-ccprobe > "$OUT" 2> "$OUT.err"
rc=$?
if [ $rc -ne 0 ]; then
	echo "B25-CHECK FAIL probe rc=$rc"
	head -n 5 "$OUT.err"
	exit 1
fi
if diff -u "$GOLDEN" "$OUT" > "$DIFF"; then
	echo "B25-CHECK PASS"
else
	echo "B25-CHECK FAIL"
	head -n 80 "$DIFF"
	exit 1
fi
