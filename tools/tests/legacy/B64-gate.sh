# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B64-guest.txt
DIFF=/tmp/B64-guest.diff
export HOME=/tmp
/usr/local/bin/B64-probe all > "$OUT.raw" 2>&1
/usr/local/bin/B64-probe cssm2 >> "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B64/B64-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B64-CHECK PASS"
else
	echo "B64-CHECK FAIL"
	head -n 120 "$DIFF"
fi
