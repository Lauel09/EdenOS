# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B88-guest.txt
DIFF=/tmp/B88-guest.diff
FILTER='^(key|key-ext|key-attrs|serial|norm-subject|norm-issuer|policy|base64|base64-line64|base64-line76|base64-decode|random|transform-digest|transform-encode|transform-decode|digest-sha256|encode-b64|decode-b64|type-ids|type-id):'
export HOME=/tmp
/usr/local/bin/B88-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
grep -E "$FILTER" /usr/local/share/B88/B88-probe.host.txt > "$OUT.host"
grep -E "$FILTER" "$OUT" > "$OUT.guest"
if diff -u "$OUT.host" "$OUT.guest" > "$DIFF" 2>&1; then
	echo "B88-CHECK PASS"
else
	echo "B88-CHECK FAIL"
	head -n 120 "$DIFF"
fi
