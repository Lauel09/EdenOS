#!/bin/bash
# D5-milestone-gate.sh -- D5 sprint-11 milestone gate.
#
#   tools/tests/D5-milestone-gate.sh [n]
#
# Runs the strict suite (tools/tests/D5-hostbin/run.sh) and the A7 export gate,
# then applies the lane's actual milestone threshold: at least 25 host-built
# binaries must produce host-identical output, at least five of them must be
# unmodified binaries copied from the host's own /usr/bin, and the libSystem
# ABI gate must pass.  Every FAIL line from the strict gate is printed verbatim
# so a gap is never hidden by the milestone verdict.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
N=${1:-1}
LOG="out/D5-milestone-$N.log"
A7LOG="out/D5-milestone-$N.a7.log"
mkdir -p out

echo "D5-milestone: strict suite -> $LOG"
bash "$HERE/D5-hostbin/run.sh" "$N" > "$LOG" 2>&1
strict_rc=$?
cat "$LOG"
echo "D5-milestone: strict suite rc=$strict_rc"

echo "D5-milestone: A7 libSystem export gate -> $A7LOG"
bash "$HERE/A7-export-gate.sh" > "$A7LOG" 2>&1
a7_rc=$?
tail -5 "$A7LOG"

matching=$(grep '^PASS ' "$LOG" | awk '{print $2}' | sort -u | wc -l | tr -d ' ')
usr=$(grep '^PASS usr_' "$LOG" | awk '{print $2}' | sort -u | wc -l | tr -d ' ')
echo "D5-milestone: $matching distinct binaries host-identical ($usr from host /usr/bin)"
grep '^FAIL ' "$LOG" || true

reason=""
[ "$matching" -ge 25 ] || reason="$reason fewer-than-25-matching($matching)"
[ "$usr" -ge 5 ] || reason="$reason fewer-than-5-host-usr-bin($usr)"
[ "$a7_rc" -eq 0 ] || reason="$reason A7-export-gate-failed"

if [ -n "$reason" ]; then
    echo "D5-milestone: FAIL$reason"
    exit 1
fi
echo "D5-milestone: PASS $matching unmodified host-built binaries match the host"
echo "D5-milestone: outstanding gaps are listed above (cross-lane requests in Docs/handoff/D5.md)"
exit 0
