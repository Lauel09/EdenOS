#!/bin/sh
# D16 compositor draw proof: read /dev/fb pixels before and after WindowServer.
#
# d14drawtest paints a known scene (blue background, red rect, green tri).
# d16fbprobe then reads pixels from the same framebuffer.  WindowServer is
# loaded with RV_DRAW_PROOF=1: it clears the fb to black and paints one magenta
# rect, logging D16WS-DRAW-OK.  Reading the pixels again proves the compositor
# (not just the low-level d14drawtest path) actually wrote to the framebuffer.
#
# The test fails fast and loudly if WindowServer dies before its marker, so a
# SIGBUS regression is never mistaken for a non-drawing compositor.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/wsdrawshot}
mkdir -p "$OUT"

"$ROOT/tools/xnu-boot.sh" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/wsdrawshot-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws-draw.plist" \
    --stop-on '^WSDRAW-DONE' \
    --screendump "$OUT/ws.ppm@D16WS-DRAW-OK" \
    --secs 300 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
if [ ! -f "$log" ]; then
    echo "wsdrawshot: no serial log (boot never started)" >&2
    exit 1
fi
# Serial output can interleave "DRAW-EXIT=0" onto the preceding probe line;
# the echoed command itself contains "$?" so this cannot false-match it.
if ! grep -a -q 'DRAW-EXIT=0' "$log"; then
    echo "wsdrawshot: d14drawtest did not complete (DRAW-EXIT=0 missing)" >&2
    exit 1
fi
if ! grep -a -q -E '(^|WindowServer\[[0-9a-f:]+\] )D16WS-DRAW-OK' "$log"; then
    echo "wsdrawshot: WindowServer never reached D16WS-DRAW-OK (SIGBUS?)" >&2
    grep -a -E 'signal 10|SIGBUS|crashed:' "$log" | tail -5 >&2 || true
    exit 1
fi

python3 - "$log" <<'PY'
import re, sys

raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
raw = raw.replace("\r", "")
probe = {}
for tag, x, y, value in re.findall(
        r"FBPROBE\s+(\S+)\s+\((\d+),(\d+)\)=0x([0-9a-fA-F]+)", raw):
    probe[tag, int(x), int(y)] = int(value, 16) & 0xFFFFFF

BLUE, BLACK, MAGENTA = 0x0000FF, 0x000000, 0xFF00FF
# A0: WindowServer now fills the desktop with its ravyn-chosen default
# background instead of black; the recomposited region proves that fill.
BG = 0x1A2942   # RGB(26,41,66) = O2 fill (0.10, 0.16, 0.26)
missing = [k for k in (("before",600,400), ("before",200,150),
                       ("before",200,650), ("after",600,400),
                       ("after",200,150), ("after",200,650)) if k not in probe]
if missing:
    sys.exit("wsdrawshot: missing FBPROBE lines: %r" % (missing,))

bad = []
def check(desc, got, want):
    if got != want:
        bad.append("%s: got 0x%06x, want 0x%06x" % (desc, got, want))

check("before(600,400) background", probe["before",600,400], BLUE)
check("before(200,150) background", probe["before",200,150], BLUE)
check("before(200,650) background", probe["before",200,650], BLUE)
check("after(600,400) recomposited", probe["after",600,400], BG)
band150 = probe["after",200,150]
band650 = probe["after",200,650]
if MAGENTA not in (band150, band650):
    bad.append("magenta rect missing: (200,150)=0x%06x (200,650)=0x%06x" %
               (band150, band650))
if MAGENTA in (band150, band650) and BG not in (band150, band650):
    bad.append("expected one magenta and one background probe band")

if bad:
    sys.exit("wsdrawshot: pixel assertions failed:\n  " + "\n  ".join(bad))
print("wsdrawshot: guest fb probes prove WindowServer recomposited the framebuffer")
PY

if [ -f "$OUT/ws.ppm" ]; then
    # The guest probe pins the magenta band's y orientation, so the host-side
    # PPM check asserts only the recomposited default background here.
    # A0: avoid (600,380,60,40) -- the visible arrow now starts at the
    # display centre and overlaps that band.  (600,600) is plain desktop.
    python3 "$ROOT/tools/fbcheck.py" "$OUT/ws.ppm" \
        --expect 600,600,60,40=1a2942:0.95
fi
echo "wsdrawshot: PASS (compositor pixels visible in guest framebuffer)"
