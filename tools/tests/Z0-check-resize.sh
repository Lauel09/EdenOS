#!/bin/sh
# Z0 mouse-resize gate.  Usage: sh tools/tests/Z0-check-resize.sh <outdir>
set -eu
OUT=${1:?need out dir}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Z0-check-resize: no serial log" >&2; exit 1; }
fail() { echo "Z0-check-resize: FAIL: $*" >&2; exit 1; }

grep -a -q '^Z0-RESIZE-READY' "$log" || fail "window never became ready"
frame=$(grep -a '^Z0-RESIZE-FRAME=' "$log" | tail -1 | tr -d '\r')
[ -n "$frame" ] || fail "app never reported its frame"
grep -a -q '^Z0-RESIZE-DONE' "$log" || fail "app never finished"
echo "Z0-check-resize: final frame $frame"

vals=${frame#Z0-RESIZE-FRAME=}
ox=${vals%%,*}; rest=${vals#*,}; oy=${rest%%,*}; rest=${rest#*,}
w=${rest%%,*}; h=${rest##*,}
echo "Z0-check-resize: origin ($ox,$oy) size ${w}x${h}"
# Initial frame size: content 200x200 + frame decorations ~= 202x232.  A drag
# of +100 right / +80 up must grow width to ~302 and height to ~312.
if [ "$w" -lt 290 ]; then
    fail "window width did not grow (got $w, expected >=290)"
fi
if [ "$h" -lt 295 ]; then
    fail "window height did not grow (got $h, expected >=295)"
fi
grep -a -q 'Z0-RESIZE-START' "$log" || fail "WS never started a resize drag"
grep -a -q 'Z0-RESIZE-DRAG' "$log" || fail "WS never received resize motion"
[ -f "$OUT/win.ppm" ] || fail "no screendump"
echo "Z0-check-resize: PASS"
