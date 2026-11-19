#!/bin/sh
# w4-abidiff-gate.sh - fail if the abidiff "missing exports" count regresses.
#
# Usage: w4-abidiff-gate.sh [--sysroot DIR] [--sdk DIR]
#
# Runs tools/abidiff.py over a sysroot and compares the total number of
# SDK exports ravyn does not provide against the checked-in baseline.  The
# baseline is deliberately per-total (not per-library): Apple's SDK changes
# between versions, and the contract is "never make parity worse", not "hit an
# exact number".  Wire into CI from run-tests.sh (owned by W3) with:
#     sh tools/tests/w4-abidiff-gate.sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
TOOLS=$(CDPATH= cd -- "$HERE/.." && pwd)
ROOT=$(CDPATH= cd -- "$TOOLS/.." && pwd)
cd "$ROOT"

SYSROOT=${SYSROOT:-../build/sysroot}
SDK=${SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
BASE=${BASE:-$HERE/w4-abidiff-baseline.txt}
[ -f "$BASE" ] || { echo "w4-abidiff-gate: baseline $BASE missing" >&2; exit 2; }
BASELINE=$(awk 'NR==1{print $1}' "$BASE")
[ -n "$BASELINE" ] || { echo "w4-abidiff-gate: bad baseline" >&2; exit 2; }

CSV=$(mktemp "${TMPDIR:-/tmp}/w4-abidiff.XXXXXX")
DET=$(mktemp "${TMPDIR:-/tmp}/w4-abidiff-detail.XXXXXX")
trap 'rm -f "$CSV" "$DET"' EXIT

python3 -I "$TOOLS/abidiff.py" "$SYSROOT" --sdk "$SDK" \
    --csv "$CSV" --details "$DET" -q
NOW=$(awk -F, 'NR>1 {gsub(/"/,"",$5); if($5!="") s+=$5} END{print s+0}' "$CSV")
[ -n "$NOW" ] || NOW=0
echo "w4-abidiff-gate: missing=$NOW baseline=$BASELINE"
if [ "$NOW" -gt "$BASELINE" ]; then
    echo "w4-abidiff-gate: FAIL - missing exports increased" >&2
    exit 1
fi
echo "w4-abidiff-gate: PASS"
exit 0
