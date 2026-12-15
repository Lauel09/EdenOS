# SPDX-License-Identifier: MPL-2.0
set -u
OUT=/tmp/B92-guest.txt
DIFF=/tmp/B92-guest.diff
EXCLUDE='^(global/null-dns:|null-dns:)'
export HOME=/tmp
/usr/local/bin/B92-probe > "$OUT.raw" 2>&1
grep -v "EDEN-UNIMPL" "$OUT.raw" > "$OUT"
grep -v -E "$EXCLUDE" /usr/local/share/B92/B92-probe.host.txt > "$OUT.host"
grep -v -E "$EXCLUDE" "$OUT" > "$OUT.guest"
if diff -u "$OUT.host" "$OUT.guest" > "$DIFF" 2>&1; then
	echo "B92-CHECK PASS"
else
	echo "B92-CHECK FAIL"
	head -n 120 "$DIFF"
fi
