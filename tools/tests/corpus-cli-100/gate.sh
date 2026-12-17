#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Gate: compare the guest corpus output against the host golden and write the PASS marker.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
GUEST=${1:-$HERE/corpus.guest.txt}
MARK=$HERE/../CORPUS-CLI-100-PASS
out=$(python3 "$HERE/compare.py" "$HERE/corpus.host.txt" "$GUEST")
printf '%s\n' "$out" | grep -E '^(DIFF|MISSING|SUMMARY)'
sum=$(printf '%s\n' "$out" | grep '^SUMMARY' || true)
if [ "$sum" = "SUMMARY pass=100 diff=0 missing=0 total=100" ]; then
	echo "CORPUS-CLI-100 PASS" > "$MARK"
	echo "wrote $MARK"
else
	echo "CORPUS-CLI-100 FAIL: ${sum:-no summary}"
	exit 1
fi
