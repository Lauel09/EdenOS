# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B73-guest.txt
DIFF=/tmp/B73-guest.diff
export HOME=/tmp
/usr/local/bin/B73-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B73/B73-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B73-CHECK PASS"
else
	echo "B73-CHECK FAIL"
	head -n 120 "$DIFF"
fi
