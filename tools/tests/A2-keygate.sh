#!/bin/sh
# A2 gate: QMP-typed keys must reach the focused app's NSEvent pump with Apple
# kVK_* keyCodes, correct characters and host-matching modifierFlags.
# One boot proves backlog items 1 (abc -> 3 NSKeyDown) and 2 (modifier flags).
# Usage: sh tools/tests/A2-keygate.sh out/A2-key-1
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/A2-key-1}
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
printf 'A2 %s %s keygate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "A2-keygate: took $SLOT"

sh "$ROOT/tools/tests/w2-build-keyapp.sh"
sh "$ROOT/tools/tests/w1-build-ws.sh"
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

M1=A2KEY; M2=STOP
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/A2-key-serial.txt" \
    --input-script "$ROOT/tools/tests/A2-key.qmp" \
    --stop-on "$M1-$M2-$((6*7))" \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "A2-keygate: no serial log" >&2; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "A2-keygate: key app never became ready" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "A2-keygate: QMP injector failed:" >&2; cat "$OUT/qmp-input.log" >&2; exit 1
fi
echo "---- app KEYFULL lines ----"
grep -a '^KEYFULL ' "$log" | head -20 || true

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
lines = re.findall(r"KEYFULL code=0x([0-9a-fA-F]+) chars=([^\s]*) charsIg=([^\s]*) mods=0x([0-9a-fA-F]+)", raw)
if not lines:
    sys.exit("A2-keygate: FAIL no KEYFULL lines reached the app")
ev = [(int(c,16), ch, ig, int(m,16)) for c,ch,ig,m in lines]
print("A2-keygate: app events = %r" % (ev,))
# item 1: abc -> 3 keyDown events with Apple keyCodes and characters.
want = [(0x00,"a"),(0x0b,"b"),(0x08,"c")]
for code, ch in want:
    if not any(c == code and s == ch for c,s,ig,m in ev):
        sys.exit("A2-keygate: FAIL missing NSKeyDown code=0x%02x chars=%s" % (code, ch))
print("A2-keygate: KEYS PASS (abc -> 3 NSKeyDown with kVK codes 0x00/0x0b/0x08)")

# item 2: host-matching NSEventModifierFlags (SDK NSEvent.h / host probe).
# Apple keeps Shift in charactersIgnoringModifiers ("A"; D1-hostprobe.m).
shift = [e for e in ev if e[1] == "A" and e[2] == "A"]
if not shift or not any(e[3] == 0x20000 for e in shift):
    sys.exit("A2-keygate: FAIL Shift+a modifierFlags != 0x20000: %r" % (shift,))
# Each modifier key is held alone with 'a'; SDK NSEvent.h / host probe gives
# exact device-independent flags for the four modifiers. Match on
# charactersIgnoringModifiers: per the host (D1-hostprobe.host.txt) Control+a
# gives characters U+0001 and Option+a gives U+00E5, both with charsIg "a".
for name, bit in (("Command", 0x100000), ("Control", 0x40000),
                  ("Alternate", 0x80000)):
    if not any(e[2] == "a" and e[3] == bit for e in ev):
        sys.exit("A2-keygate: FAIL %s+a modifierFlags != 0x%x: %r" %
                 (name, bit, ev))
print("A2-keygate: MODIFIERS PASS (Shift=0x20000, Command=0x100000, "
      "Control=0x40000, Alternate=0x80000)")
PY
echo "A2-keygate: PASS (out=$OUT)"
