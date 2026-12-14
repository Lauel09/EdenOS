#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B25 guest gate for the Security trusted-roots probe. PASS only on an empty diff.
GOLDEN=/usr/local/share/B25/B25-secprobe.eden.txt
T=${TMPDIR:-/tmp}
OUT=$T/B25sec.out
DIFF=$T/B25sec.diff
/usr/local/bin/B25-secprobe /usr/local/share/B25/ca.pem /usr/local/share/B25/srv.pem > "$OUT" 2> "$OUT.err"
rc=$?
if [ $rc -ne 0 ]; then
	echo "B25-SEC-CHECK FAIL probe rc=$rc"
	head -n 5 "$OUT.err"
	exit 1
fi
if diff -u "$GOLDEN" "$OUT" > "$DIFF"; then
	echo "B25-SEC-CHECK PASS"
else
	echo "B25-SEC-CHECK FAIL"
	head -n 40 "$DIFF"
	exit 1
fi
