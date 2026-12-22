# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B84-guest.txt
DIFF=/tmp/B84-guest.diff
FILTER='^(summary|common-name|common-names|organization|org-unit|country|emails|rfc822|dns):'
export HOME=/tmp
/usr/local/bin/B84-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
grep -E "$FILTER" /usr/local/share/B84/B84-probe.host.txt > "$OUT.host"
grep -E "$FILTER" "$OUT" > "$OUT.guest"
if diff -u "$OUT.host" "$OUT.guest" > "$DIFF" 2>&1; then
	echo "B84-CHECK PASS"
else
	echo "B84-CHECK FAIL"
	head -n 120 "$DIFF"
fi
