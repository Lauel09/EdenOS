# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B66-guest.txt
DIFF=/tmp/B66-guest.diff
export HOME=/tmp
/usr/local/bin/B66-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B66/B66-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B66-CHECK PASS"
else
	echo "B66-CHECK FAIL"
	head -n 120 "$DIFF"
fi
