# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B62-guest.txt
DIFF=/tmp/B62-guest.diff
export HOME=/tmp
/usr/local/bin/B62-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B62/B62-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B62-CHECK PASS"
else
	echo "B62-CHECK FAIL"
	head -n 120 "$DIFF"
fi
