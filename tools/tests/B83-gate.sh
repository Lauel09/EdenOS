# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B83-guest.txt
DIFF=/tmp/B83-guest.diff
export HOME=/tmp
/usr/local/bin/B83-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
if diff -u /usr/local/share/B83/B83-probe.host.txt "$OUT" > "$DIFF" 2>&1; then
	echo "B83-CHECK PASS"
else
	echo "B83-CHECK FAIL"
	head -n 120 "$DIFF"
fi
