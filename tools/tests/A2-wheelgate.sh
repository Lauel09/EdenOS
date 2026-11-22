#!/bin/sh
# A2 gate: wheel event reaches CoreGraphics/WindowServer and (with A1's
# NSApplication NSScrollWheel case) the app's NSEvent pump.  One boot proves
# the 4-byte IntelliMouse protocol, REL_WHEEL capability, libinput scroll,
# WS NSScrollWheel delivery and the CGEvent scroll ABI.
# Usage: sh tools/tests/A2-wheelgate.sh out/A2-wheel-1
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/A2-wheel-1}
mkdir -p "$OUT"

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'A2 %s %s wheelgate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "A2-wheelgate: took $SLOT"

sh "$ROOT/tools/tests/w2-build-keyapp.sh"
sh "$ROOT/tools/tests/w1-build-ws.sh"
sh "$ROOT/tools/tests/Y1-build-cgevent.sh"
sh "$ROOT/tools/tests/A2-build-cgprobe.sh"
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

M1=A2WHEEL; M2=STOP
export QMP_INPUT_TIMELINE="$OUT/qmp-timeline.txt"
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/A2-wheel-serial.txt" \
    --input-script "$ROOT/tools/tests/A2-wheel.qmp" \
    --stop-on "$M1-$M2-$((6*7))" \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "A2-wheelgate: no serial log" >&2; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "A2-wheelgate: key app never became ready" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "A2-wheelgate: QMP injector failed:" >&2; cat "$OUT/qmp-input.log" >&2; exit 1
fi
echo "---- kernel/WS scroll markers ----"
grep -a -E 'ps2: i8042|A2 SCROLL|Unhandled input event' "$log" | head -30 || true
echo "---- CGEvent probe ----"
grep -a 'A2CG ' "$log" | head -10 || true
echo "---- app scroll events ----"
grep -a '^SCROLL ' "$log" | head -20 || true

python3 - "$log" "$OUT/qmp-timeline.txt" <<'PY'
import datetime, os, re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
m = re.search(r"ps2: i8042 keyboard/mouse polling enabled \(translate=\d+ mouse=(\d+)-byte\)", raw)
if not m or m.group(1) != "4":
    sys.exit("A2-wheelgate: FAIL kernel did not enable 4-byte IntelliMouse packets: %r" %
             (m.group(0) if m else None))
print("A2-wheelgate: PS2 PASS (4-byte wheel packets)")

sc = [(float(x), float(y)) for x, y in
      re.findall(r"A2 SCROLL dx=([-0-9.]+) dy=([-0-9.]+)", raw)]
print("A2-wheelgate: WS scroll deltas = %r" % (sc,))
if not any(y > 0 for x, y in sc) or not any(y < 0 for x, y in sc):
    sys.exit("A2-wheelgate: FAIL WS did not see both scroll-up (+) and scroll-down (-)")
print("A2-wheelgate: WS SCROLL PASS (host sign: wheel-up -> +deltaY)")

cg = dict(re.findall(r"A2CG (\w+)[ =]([^\r\n]+)", raw))
for key, want in (("ppl", "10.0"),
                  ("line", "type=22 d=3 f=3.0 p=30.0"),
                  ("pixel", "type=22 d=2 f=2.5 p=25.0")):
    if cg.get(key, "").strip() != want:
        sys.exit("A2-wheelgate: FAIL CGEvent %s=%r want %r" % (key, cg.get(key), want))
print("A2-wheelgate: CGEVENT PASS (host-matching line/pixel fields)")

app = re.findall(r"(?m)^SCROLL dx=([-0-9.]+) dy=([-0-9.]+)", raw)
if not app:
    reason = ("APP-DELIVERY PENDING: Frameworks/AppKit/NSApplication.m has no "
              "NSScrollWheel case (A1 lane); WS delivered type 22 with the "
              "host-matching delta")
    if os.environ.get("A2_SKIP_APP") == "1":
        print("A2-wheelgate: " + reason + " [skipped by A2_SKIP_APP]")
    else:
        sys.exit("A2-wheelgate: FAIL " + reason)
else:
    print("A2-wheelgate: APP SCROLL PASS (NSEvent type=%d): %r" % (22, app))

# Backlog 4: QMP move -> WS event latency.  The guest logs UTC; the host
# timeline is epoch time, so the two clocks are directly comparable.
def guest_epoch(s):
    d = datetime.datetime.strptime(s, "%Y-%m-%d %H:%M:%S.%f")
    return d.replace(tzinfo=datetime.timezone.utc).timestamp()

try:
    tl = [(float(t), a) for t, a in
          (ln.rstrip().split(" ", 1) for ln in open(sys.argv[2]))]
    injected = next(t for t, a in tl if a == "rel x -341")
    keyed = next(t for t, a in tl if a == "key a")
    mm = re.search(r"(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+) WindowServer\[.*?\] "
                   r"Input event: type=MOTION", raw)
    km = re.search(r"(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+) WindowServer\[.*?\] "
                   r"Z1 KEY key=30 ", raw)
    if mm and km:
        gmove, gkey = guest_epoch(mm.group(1)), guest_epoch(km.group(1))
        # Remove the fixed host/guest clock offset measured from the key pair.
        latency = (gmove - injected) - (gkey - keyed)
        print("A2-wheelgate: MOTION LATENCY %.3f s (QMP inject -> WS; "
              "clock-calibrated)" % latency)
except (OSError, StopIteration, ValueError) as e:
    print("A2-wheelgate: MOTION LATENCY unavailable: %s" % e)
PY
echo "A2-wheelgate: PASS (out=$OUT)"
