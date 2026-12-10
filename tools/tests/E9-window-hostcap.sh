#!/bin/sh
# E9 host reference capture: build E9-window-hostcap.m with Apple's SDK, show
# the window on the host, and capture it with `screencapture -l <windowid> -o`.
# The PNG stays in out/ (scratch); only stats/digests are committed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
HERE=$ROOT/tools/tests
OUT=${1:-out/E9-hostcap}
mkdir -p "$OUT"
SDK=$(xcrun --show-sdk-path)
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework AppKit -framework Foundation -lobjc \
    -o "$OUT/E9-window-hostcap" "$HERE/E9-window-hostcap.m"

"$OUT/E9-window-hostcap" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt" &
pid=$!
trap 'kill $pid 2>/dev/null || true' EXIT HUP INT TERM
wid=''
for i in $(seq 1 80); do
    wid=$(grep -a -m1 '^E9-HOST-WINID=' "$OUT/stdout.txt" 2>/dev/null | cut -d= -f2 || true)
    [ -n "$wid" ] && break
    sleep 0.25
done
[ -n "$wid" ] || { echo "E9-hostcap: no window id (see $OUT/stdout.txt, $OUT/stderr.txt)" >&2; exit 1; }
sleep 2
screencapture -x -o -l"$wid" "$OUT/window.png"
wait $pid || true
python3 - "$OUT/window.png" "$wid" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
w, h = struct.unpack('>II', d[16:24])
print('E9-hostcap: window id=%s PNG %dx%d' % (sys.argv[2], w, h))
PY
echo "E9-hostcap: PASS host window captured to $OUT/window.png"
