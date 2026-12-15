# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B77-guest.txt
DIFF=/tmp/B77-guest.diff
export HOME=/tmp
/usr/local/bin/B77-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B77/B77-probe.eden.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B77-CHECK PASS"
else
	echo "B77-CHECK FAIL"
	head -n 120 "$DIFF"
fi
