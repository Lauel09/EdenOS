# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B90-guest.txt
DIFF=/tmp/B90-guest.diff
EXCLUDE='^(global/null-dns:|null-dns:)'
export HOME=/tmp
/usr/local/bin/B90-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
grep -v -E "$EXCLUDE" /usr/local/share/B90/B90-probe.host.txt > "$OUT.host"
grep -v -E "$EXCLUDE" "$OUT" > "$OUT.guest"
if diff -u "$OUT.host" "$OUT.guest" > "$DIFF" 2>&1; then
	echo "B90-CHECK PASS"
else
	echo "B90-CHECK FAIL"
	head -n 120 "$DIFF"
fi
