# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B71-guest.txt
DIFF=/tmp/B71-guest.diff
export HOME=/tmp
/usr/local/bin/B71-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B71/B71-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B71-CHECK PASS"
else
	echo "B71-CHECK FAIL"
	head -n 120 "$DIFF"
fi
