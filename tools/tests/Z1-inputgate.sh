#!/bin/sh
# Z1 combined input gate (backlog items 1 and 3): one boot proves Apple-default
# key repeat, modifier flags, right-click and drag delivery.  Takes a bootslot.
# Usage: sh tools/tests/Z1-inputgate.sh out/Z1-input-1
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh")/coord
OUT=${1:-out/Z1-input-1}
mkdir -p "$OUT"

slot=""
while [ -z "$slot" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then slot=$n; break; fi
    done
    [ -n "$slot" ] || sleep 20
done
echo "Z1 $(date +%s)" > "$COORD/bootslot.$slot/owner"
cleanup() {
    rm -f "$COORD/bootslot.$slot/owner"
    rmdir "$COORD/bootslot.$slot" 2>/dev/null || true
}
trap cleanup EXIT

sh "$ROOT/tools/tests/w2-build-keyapp.sh"
# w1-build-ws.sh writes /usr/local/bin/WindowServer, but the launchd job in
# org.ravyn.w2cursor.plist launches the WindowServer.app bundle.  Stage the
# just-built binary into the private sysroot's bundle so the guest runs it.
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
# Do not let the literal marker appear in the echoed boot command line.
M1=W2KEYAPP; M2=DONE
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/Y1-input-serial.txt" \
    --input-script "$ROOT/tools/tests/Z1-repeat.qmp" \
    --stop-on "$M1-$M2" \
    --secs 150 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "Z1-inputgate: no serial log"; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "Z1-inputgate: FAIL app never became ready"; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "Z1-inputgate: FAIL QMP injector error:"; cat "$OUT/qmp-input.log"; exit 1
fi
echo "---- Z1 key markers ----"
grep -a 'Z1 KEY' "$log" | head -25 || true
echo "---- app mouse markers ----"
grep -a '^MOUSE ' "$log" | head -25 || true

python3 - "$log" <<'PY'
import re, statistics, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
# NSLog prefix: 2026-11-21 18:40:12.123 WindowServer[pid:tid]
pat = re.compile(r"(\d{2}):(\d{2}):(\d{2})\.(\d+).*?Z1 KEY key=(\d+) "
                 r"kvk=([0-9a-f]+) code=(\d+) mods=0x([0-9a-f]+) repeat=([01])")
ev = []
for m in pat.finditer(raw):
    h, mi, s, frac, key, kvk, code, mods, rep = m.groups()
    t = int(h)*3600 + int(mi)*60 + int(s) + int(frac)/1000.0
    ev.append((t, int(key), int(mods,16), int(rep)))
print("Z1-inputgate: key markers=%d" % len(ev))
if not ev: sys.exit("Z1-inputgate: FAIL no Z1 KEY markers (WSInput not rebuilt?)")

a = [e for e in ev if e[1] == 30]   # evdev 'a'
presses = [e for e in a if e[3] == 0]
if len(presses) < 5:
    sys.exit("Z1-inputgate: FAIL only %d initial 'a' presses" % len(presses))
t0 = presses[0][0]
# Repeats belonging to the first (1.6 s) hold, before the next press.
reps = [e[0] for e in a if e[3] == 1 and t0 < e[0] < presses[1][0]]
print("Z1-inputgate: repeats=%d first-gap=%.3f gaps=%s" %
      (len(reps), (reps[0]-t0) if reps else -1,
       ["%.3f" % (reps[i]-reps[i-1]) for i in range(1,len(reps))]))
if len(reps) < 8:
    sys.exit("Z1-inputgate: FAIL only %d repeats in 1.6 s hold" % len(reps))
first_gap = reps[0] - t0
if not (0.30 <= first_gap <= 0.85):
    sys.exit("Z1-inputgate: FAIL first repeat after %.3fs, want ~0.500s" % first_gap)
gaps = [reps[i]-reps[i-1] for i in range(1,len(reps))]
med = statistics.median(gaps)
if not (0.05 <= med <= 0.15):
    sys.exit("Z1-inputgate: FAIL median repeat gap %.3fs, want ~0.0833s" % med)
print("Z1-inputgate: REPEAT PASS (delay %.3fs, interval %.3fs)" % (first_gap, med))

want = {"Shift":0x20000, "Control":0x40000, "Option":0x80000, "Command":0x100000}
for name, bit in want.items():
    if not any((e[2] & bit) == bit for e in presses):
        sys.exit("Z1-inputgate: FAIL no 'a' press with %s flag 0x%x" % (name, bit))
print("Z1-inputgate: MODIFIERS PASS (Shift/Control/Option/Command bits seen)")

# Item 2: Cmd+Q/W/H must not be swallowed by WindowServer; q=0x10, w=0x11,
# h=0x23 in evdev.  All must carry the Command bit.
for evdev, name in ((16,"Q"), (17,"W"), (35,"H")):
    if not any(e[1] == evdev and (e[2] & 0x100000) == 0x100000
               for e in ev):
        sys.exit("Z1-inputgate: FAIL Cmd+%s (evdev %d) not delivered" %
                 (name, evdev))
print("Z1-inputgate: SHORTCUTS PASS (Cmd+Q/W/H delivered to the app)")

mouse = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
for marker in ("MOUSE right down", "MOUSE right up", "MOUSE drag"):
    if marker not in mouse:
        sys.exit("Z1-inputgate: FAIL missing %s" % marker)
print("Z1-inputgate: MOUSE PASS (right-click and drag reached the app)")
print("Z1-inputgate: ALL PASS")
PY
