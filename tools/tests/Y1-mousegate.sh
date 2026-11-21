#!/bin/sh
# Y1 gate (item 3): a QMP click at a known screen coordinate must reach the
# app as mouseDown/mouseUp with window-relative locationInWindow (origin
# bottom-left, as on macOS) and clickCount 1 then 2.
# Usage: sh tools/tests/Y1-mousegate.sh out/Y1-input-4
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/Y1-input-4}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Y1-mousegate: no serial log at $log"; exit 1; }

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
ev = re.findall(r"MOUSE (down|up) loc=([0-9.\-]+),([0-9.\-]+) click=(\d+)", raw)
print("Y1-mousegate: events=%r" % (ev,))
if not ev:
    sys.exit("Y1-mousegate: FAIL no mouse events reached the app")

# WS placed the pointer at screen (299,263); the window frame is (98,97).
# macOS locationInWindow is screen minus frame origin, origin bottom-left.
want = (201.0, 166.0)
for state, xs, ys, cnt in ev:
    x, y = float(xs), float(ys)
    if abs(x - want[0]) > 1.0 or abs(y - want[1]) > 1.0:
        sys.exit("Y1-mousegate: FAIL location %.1f,%.1f != %.1f,%.1f" %
                 (x, y, want[0], want[1]))

for want_click in ("1", "2"):
    if not any(c == want_click and s == "down" for s, _, _, c in ev):
        sys.exit("Y1-mousegate: FAIL no mouseDown with clickCount %s" % want_click)
print("Y1-mousegate: PASS (window coords + clickCount 1 and 2; Apple bottom-left origin)")
PY
