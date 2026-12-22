# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B65-guest.txt
DIFF=/tmp/B65-guest.diff
export HOME=/tmp
/usr/local/bin/B65-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B65/B65-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B65-CHECK PASS"
else
	echo "B65-CHECK FAIL"
	head -n 120 "$DIFF"
fi
