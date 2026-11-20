#!/bin/sh
# W1 gate 4 checker: run the pixel assertions from wsdrawshot.sh against an
# out dir produced by w1-runboot.sh (which handles the shared boot lock).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/W1-drawshot-1}
log="$OUT/serial.log"
if [ ! -f "$log" ]; then
    echo "W1-check-draw: no serial log" >&2; exit 1
fi
if ! grep -a -q '^DRAW-EXIT=0' "$log"; then
    echo "W1-check-draw: d14drawtest did not complete" >&2; exit 1
fi
if ! grep -a -q -E '(^|WindowServer\[[0-9a-f:]+\] )D16WS-DRAW-OK' "$log"; then
    echo "W1-check-draw: WindowServer never reached D16WS-DRAW-OK" >&2
    grep -a -E 'signal 10|SIGBUS|crashed:' "$log" | tail -5 >&2 || true
    exit 1
fi
python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
probe = {}
for tag, x, y, value in re.findall(
        r"FBPROBE\s+(\S+)\s+\((\d+),(\d+)\)=0x([0-9a-fA-F]+)", raw):
    probe[tag, int(x), int(y)] = int(value, 16) & 0xFFFFFF
BLUE, BLACK, MAGENTA = 0x0000FF, 0x000000, 0xFF00FF
need = [("before",600,400),("before",200,150),("before",200,650),
        ("after",600,400),("after",200,150),("after",200,650)]
missing = [k for k in need if k not in probe]
if missing: sys.exit("W1-check-draw: missing FBPROBE lines: %r" % (missing,))
bad=[]
def check(d,g,w):
    if g!=w: bad.append("%s: got 0x%06x want 0x%06x"%(d,g,w))
for k in need[:3]: check(str(k),probe[k],BLUE)
check("after(600,400)",probe["after",600,400],BLACK)
b150,b650=probe["after",200,150],probe["after",200,650]
if MAGENTA not in (b150,b650): bad.append("magenta rect missing")
if MAGENTA in (b150,b650) and BLACK not in (b150,b650): bad.append("expected magenta+black bands")
if bad: sys.exit("W1-check-draw: pixel assertions failed:\n  "+"\n  ".join(bad))
print("W1-check-draw: guest fb probes prove WindowServer recomposited the framebuffer")
PY
if [ -f "$OUT/ws.ppm" ]; then
    python3 "$ROOT/tools/fbcheck.py" "$OUT/ws.ppm" --expect 600,380,60,40=000000:0.95
fi
echo "W1-check-draw: PASS"
