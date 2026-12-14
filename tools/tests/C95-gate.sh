#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SERIAL=${1:?"usage: C95-gate.sh <serial.log> [guest.txt]"}
OUT=${2:-"$HERE/../../out/C95/corpus.guest.txt"}
mkdir -p "$(dirname "$OUT")"
python3 "$HERE/corpus-cli/extract.py" "$SERIAL" "$OUT"
cmp_out=$(python3 "$HERE/corpus-cli/compare.py" "$HERE/corpus-cli/corpus.host.txt" "$OUT" || true)
printf '%s\n' "$cmp_out" | grep -v '^PASS' || true
if printf '%s\n' "$cmp_out" | grep -q '^SUMMARY .*diff=0 missing=0'; then
	echo "C95-CHECK PASS"
else
	echo "C95-CHECK FAIL"
	exit 1
fi
