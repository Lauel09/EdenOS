# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B79-guest.txt
DIFF=/tmp/B79-guest.diff
export HOME=/tmp
/usr/local/bin/B79-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B79/B79-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B79-CHECK PASS"
else
	echo "B79-CHECK FAIL"
	head -n 120 "$DIFF"
fi
