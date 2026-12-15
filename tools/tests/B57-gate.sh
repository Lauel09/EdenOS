# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B57-guest.txt
DIFF=/tmp/B57-guest.diff
export HOME=/tmp
/usr/local/bin/B57-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B57/B57-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B57-CHECK PASS"
else
	echo "B57-CHECK FAIL"
	head -n 120 "$DIFF"
fi
