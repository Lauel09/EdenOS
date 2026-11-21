#!/bin/sh
# Z9-gates.sh -- run EVERY gate claimed by the Z9 handoff from any tree.
# The merger should run this (not the per-out-dir gates: those out dirs are
# deleted by the mandatory cleanup). Six foreground boots, each with a slot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

echo "Z9-gates: tree=$ROOT date=$(date '+%F %T')"
echo "Z9-gates: 1/3 M5 scoreboard"
sh "$HERE/Y9-m5.sh"; m5=$?
echo "Z9-gates: 2/3 sqlite3 + jq"
sh "$HERE/Z9-tools.sh"; tools=$?
echo "Z9-gates: 3/3 regression floor"
sh "$HERE/Y9-regfloor.sh"; floor=$?

echo "==================== Z9 GATE SUMMARY ===================="
echo "M5 scoreboard : $([ $m5 -eq 0 ] && echo PASS || echo FAIL)"
echo "sqlite3 + jq  : $([ $tools -eq 0 ] && echo PASS || echo FAIL)"
echo "regfloor      : $([ $floor -eq 0 ] && echo PASS || echo FAIL)"
echo "========================================================="
[ "$m5" -eq 0 ] && [ "$tools" -eq 0 ] && [ "$floor" -eq 0 ]
