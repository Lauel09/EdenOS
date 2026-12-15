# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B80-guest.txt
DIFF=/tmp/B80-guest.diff
export HOME=/tmp
/usr/local/bin/B80-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B80/B80-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B80-CHECK PASS"
else
	echo "B80-CHECK FAIL"
	head -n 120 "$DIFF"
fi
