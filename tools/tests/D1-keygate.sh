#!/bin/sh
# D1 gate: guest NSEvent fields must equal the host Mac for the same keys.
# One boot covers backlog items 2 (aA1! + Shift/Option/Cmd/Ctrl),
# 3 (dead keys + Apple-timed repeat) and 4 (Caps Lock, Up arrow, F1).
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D1-keygate}

sh "$ROOT/tools/tests/D1-hostprobe.sh" "$OUT-host" > /dev/null
sh "$ROOT/tools/tests/D1-build-keyprobe.sh" > /dev/null
sh "$ROOT/tools/tests/w1-build-ws.sh" > /dev/null
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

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
printf 'D1 %s %s keygate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D1-keygate: took $SLOT"

M1=D1KEY; M2=STOP
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/D1-key-serial.txt" \
    --input-script "$ROOT/tools/tests/D1-input.qmp" \
    --stop-on "$M1-$M2-$((6*7))" \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "D1-keygate: no serial log" >&2; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "D1-keygate: key app never became ready" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "D1-keygate: QMP injector failed:" >&2; cat "$OUT/qmp-input.log" >&2; exit 1
fi
echo "---- guest D1KEY lines ----"
grep -a '^D1KEY ' "$log" | head -30 || true

python3 - "$OUT-host/host.log" "$log" <<'PY'
import re, sys
host_raw = open(sys.argv[1], "r", encoding="utf-8", errors="replace").read()
guest_raw = open(sys.argv[2], "r", encoding="utf-8", errors="replace").read()

def tuples(raw, tag):
    pat = (tag + r" code=0x([0-9a-fA-F]+) chars=(\S+) charsIg=(\S+)"
           r" mods=0x([0-9a-fA-F]+)")
    return [(int(c, 16), ch, ig, int(m, 16))
            for c, ch, ig, m in re.findall(pat, raw)]

want = tuples(host_raw, "EXPECT")
got = tuples(guest_raw, "D1KEY")
# Modifier-only key presses are NSFlagsChanged on Apple, not keyDown, and the
# host probe emits no EXPECT line for them.  A dead key has empty `chars` but
# a real `charsIg` ("e" for Option-E), so it is kept.
got = [g for g in got if g[2] != "-"]
# Autorepeat (Apple-timed, 0.5 s initial delay) may deliver a held key more
# than once; parity is about the tuple set, not repeat count here (repeat is
# checked separately in the Z1 repeat log).
got = list(dict.fromkeys(got))
print("D1: host tuples = %r" % (want,))
print("D1: guest tuples = %r" % (got,))
if not want or not got:
    sys.exit("D1-keygate: FAIL no host/guest key tuples")
missing = [w for w in want if w not in got]
if missing:
    sys.exit("D1-keygate: FAIL host/probe mismatch, missing %r" % (missing,))
print("D1-keygate: HOST PARITY PASS (%d tuples)" % len(want))

# Backlog 3: the host's UCKeyTranslate dead-key result must be composed by
# the guest's real xkbcommon compose table.
m = re.search(r"DEAD hex=([0-9A-F-]+)", host_raw)
if not m:
    sys.exit("D1-keygate: host dead-key probe did not compose")
dead = m.group(1)
if not any(g[1] == dead for g in got):
    sys.exit("D1-keygate: FAIL guest dead-key composition missing %s" % dead)
print("D1-keygate: DEAD KEY PASS (%s)" % dead)
PY
echo "D1-keygate: PASS (out=$OUT)"
