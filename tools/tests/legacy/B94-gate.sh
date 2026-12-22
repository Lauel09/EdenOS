# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B94-guest.txt
GOLD=/tmp/B94-golden.txt
DIFF=/tmp/B94-guest.diff
export HOME=/tmp
/usr/local/bin/B94-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
cp /usr/local/share/B94/B94-probe.host.txt "$GOLD"
if diff -u "$GOLD" "$OUT" > "$DIFF" 2>&1; then
	echo "B94-CHECK PASS"
else
	echo "B94-CHECK FAIL"
	grep -n 'child timeout\|child signal\|child exit' "$OUT.raw" | head -n 20
	head -n 120 "$DIFF"
fi
