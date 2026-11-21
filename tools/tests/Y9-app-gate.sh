#!/bin/sh
# Y9-app-gate.sh -- score M5 item 3 (host-built AppKit app) from one boot.
#
#   tools/tests/Y9-app-gate.sh out/Y9-app-1
#
# PASS requires the guest to reach Y9APP-WINDOW-OK and the framebuffer dump
# to contain the app's green NSView.  Otherwise the gate prints a PRECISE
# blocker report (dyld/library/class/crash lines actually present in the
# guest serial log) so each blocker can be routed to its owning lane.
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/Y9-app-1}
LOG="$OUT/serial.log"
PPM="$OUT/app.ppm"

if [ ! -f "$LOG" ]; then
    echo "Y9-app-gate: BLOCKED no serial log at $LOG (boot never started)"
    exit 1
fi

echo "Y9-app-gate: out=$OUT"
blocked=0
status="$OUT/.y9-app-status"
: > "$status"

report_blockers() {
    echo "      exact guest diagnostics:"
    grep -a -iE 'dyld|Library not loaded|image not found|symbol not found|'\
'NSInvalidArgumentException|unrecognized selector|SIG[A-Z]+|crashed|'\
'AppKit|WindowServer' "$LOG" | tail -25 | sed 's/^/        /'
    # Prefer the most specific dyld lines if present.
    grep -a -E 'dyld:|Library not loaded|Reason:|Referenced from:' "$LOG" \
        | tail -12 | sed 's/^/        /'
}

if ! tr -d '\r' < "$LOG" | grep -q -F 'Y9APP-WINDOW-OK'; then
    echo "BLOCKED  M5-3  host-built Cocoa app never reached Y9APP-WINDOW-OK"
    report_blockers
    echo "M5-3 BLOCKED" >> "$status"
    blocked=$((blocked+1))
elif [ ! -f "$PPM" ]; then
    echo "BLOCKED  M5-3  app reached WINDOW-OK but no screendump was captured"
    echo "M5-3 BLOCKED" >> "$status"
    blocked=$((blocked+1))
elif ! python3 "$ROOT/tools/fbcheck.py" "$PPM" \
        --expect 500,340,120,120=00ff00:0.8; then
    echo "BLOCKED  M5-3  screendump lacks the app's green NSView pixels"
    report_blockers
    echo "M5-3 BLOCKED" >> "$status"
    blocked=$((blocked+1))
else
    echo "PASS  M5-3  host-built AppKit window visible in guest framebuffer"
    echo "M5-3 PASS" >> "$status"
fi

if tr -d '\r' < "$LOG" | grep -q -F 'Y9APP-ALL-DONE-45'; then
    echo "      boot reached Y9APP-ALL-DONE-45"
else
    echo "      note: boot did not reach Y9APP-ALL-DONE-45"
fi

if [ "$blocked" -eq 0 ]; then
    echo "Y9-app-gate: PASS (item 3)"
    exit 0
fi
echo "Y9-app-gate: BLOCKED ($blocked reason(s)); see report above"
exit 1
