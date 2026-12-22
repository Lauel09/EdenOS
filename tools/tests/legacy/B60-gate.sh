# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B60-guest.txt
DIFF=/tmp/B60-guest.diff
export HOME=/tmp
/usr/local/bin/B60-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B60/B60-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B60-CHECK PASS"
else
	echo "B60-CHECK FAIL"
	head -n 120 "$DIFF"
fi
