# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B68-guest.txt
DIFF=/tmp/B68-guest.diff
export HOME=/tmp
/usr/local/bin/B68-probe all > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B68/B68-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B68-CHECK PASS"
else
	echo "B68-CHECK FAIL"
	head -n 120 "$DIFF"
fi
