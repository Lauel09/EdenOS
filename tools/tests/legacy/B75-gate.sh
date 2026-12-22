# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B75-guest.txt
DIFF=/tmp/B75-guest.diff
export HOME=/tmp
/usr/local/bin/B75-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B75/B75-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B75-CHECK PASS"
else
	echo "B75-CHECK FAIL"
	head -n 120 "$DIFF"
fi
