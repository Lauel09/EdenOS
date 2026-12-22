# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B93-guest.txt
DIFF=/tmp/B93-guest.diff
export HOME=/tmp
/usr/local/bin/B93-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B93/B93-probe.host.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B93-CHECK PASS"
else
	echo "B93-CHECK FAIL"
	head -n 120 "$DIFF"
fi
