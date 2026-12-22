#!/bin/sh
# E9 milestone gate: one host capture + one guest boot proves that the
# unmodified host-built d5appkit reaches every window stage and that its
# content pixels match the host rendering within the stated tolerance.
#
#   sh tools/tests/E9-milestone-gate.sh [n]
# Prints PASS or a specific observed reason. Never commits images or out/.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
N=${1:-1}
GUEST=out/E9-window-stage-$N
HOST=out/E9-hostcap-$N
LOG=out/E9-milestone-$N.log
: > "$LOG"

echo "E9-milestone: host reference capture ($HOST)" | tee -a "$LOG"
if sh tools/tests/E9-window-hostcap.sh "$HOST" >> "$LOG" 2>&1; then
    echo 'E9-milestone: host capture PASS' | tee -a "$LOG"
else
    echo "E9-milestone: FAIL host capture (see $LOG)" | tee -a "$LOG"
    exit 1
fi

echo "E9-milestone: guest window stages ($GUEST)" | tee -a "$LOG"
if E9_OBSERVE=0 E9_REQUIRE='alive window-ok server-window surface flush composited' \
    sh tools/tests/E9-window-stage.sh "$N" >> "$LOG" 2>&1; then
    echo 'E9-milestone: window stages PASS' | tee -a "$LOG"
else
    echo "E9-milestone: FAIL window stages (see $LOG)" | tee -a "$LOG"
    exit 1
fi

echo 'E9-milestone: host-vs-guest content pixels' | tee -a "$LOG"
if sh tools/tests/E9-window-pixels.sh "$GUEST" "$HOST" >> "$LOG" 2>&1; then
    echo 'E9-milestone: content pixels PASS' | tee -a "$LOG"
else
    echo "E9-milestone: FAIL content pixels (see $LOG)" | tee -a "$LOG"
    exit 1
fi

echo "E9-milestone: PASS (guest=$GUEST host=$HOST)" | tee -a "$LOG"
