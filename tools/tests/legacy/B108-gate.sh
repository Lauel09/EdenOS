# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B108-guest.txt
GOLD=/tmp/B108-golden.txt
DIFF=/tmp/B108-guest.diff
export HOME=/tmp
/usr/local/bin/B108-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
cp /usr/local/share/B108/B108-probe.host.txt "$GOLD"
if diff -u "$GOLD" "$OUT" > "$DIFF" 2>&1; then
	echo "B108-CHECK PASS"
else
	echo "B108-CHECK FAIL"
	grep -n 'child timeout\|child signal\|child exit' "$OUT.raw" | head -n 20
	head -n 120 "$DIFF"
fi
