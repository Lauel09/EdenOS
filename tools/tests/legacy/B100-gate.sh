# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B100-guest.txt
GOLD=/tmp/B100-golden.txt
DIFF=/tmp/B100-guest.diff
export HOME=/tmp
/usr/local/bin/B100-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
cp /usr/local/share/B100/B100-probe.host.txt "$GOLD"
if diff -u "$GOLD" "$OUT" > "$DIFF" 2>&1; then
	echo "B100-CHECK PASS"
else
	echo "B100-CHECK FAIL"
	grep -n 'child timeout\|child signal\|child exit' "$OUT.raw" | head -n 20
	head -n 120 "$DIFF"
fi
