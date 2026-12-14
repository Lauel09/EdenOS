#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SERIAL=${1:?"usage: guest-compare.sh <serial.log> [guest.txt]"}
OUT=${2:-"$HERE/corpus.guest.txt"}
python3 "$HERE/extract.py" "$SERIAL" "$OUT"
exec python3 "$HERE/compare.py" "$HERE/corpus.host.txt" "$OUT"
