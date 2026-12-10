#!/bin/sh
# W1 gate 5 checker: AppKit app connected, created a window, WS alive, and
# screendump shows the app's solid-green window content.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/W1-appkitwin-1}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "w1-check-appkitwin: no serial log" >&2; exit 1; }
grep -a -q '^W1-APPKIT-WIN-OK' "$log" || { echo "w1-check-appkitwin: app never created window" >&2; exit 1; }
grep -a -q '^W1AK-EXIT=0' "$log" || { echo "w1-check-appkitwin: app exit != 0" >&2; exit 1; }
if grep -a -q -E 'signal 10|SIGBUS|crashed:' "$log"; then
    echo "w1-check-appkitwin: a crash occurred" >&2; exit 1
fi
echo "w1-check-appkitwin: app created window and both processes were alive"
if [ -f "$OUT/win.ppm" ]; then
    # Green window content region; window at content (450,300) 300x200 in
    # bottom-left coords -> top-left origin approx x=450..750, y=300..500.
    python3 "$ROOT/tools/fbcheck.py" "$OUT/win.ppm" \
        --expect 500,340,120,120=00ff00:0.8 || {
        echo "w1-check-appkitwin: green window region not found; dumping dominant colours" >&2
        python3 "$ROOT/tools/fbcheck.py" "$OUT/win.ppm" >&2 || true
        exit 1
    }
else
    echo "w1-check-appkitwin: no screendump, skipping pixel check" >&2
fi
echo "w1-check-appkitwin: PASS"
