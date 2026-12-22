# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B56-guest.txt
DIFF=/tmp/B56-guest.diff
export HOME=/tmp
/usr/local/bin/B56-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B56/B56-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B56-CHECK PASS"
else
	echo "B56-CHECK FAIL"
	head -n 120 "$DIFF"
fi
