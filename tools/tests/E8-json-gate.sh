#!/bin/sh
# E8 step 2 gate: the D5 nsjson probe and the E8 JSON fuzz probe, built on the
# host with Apple's SDK, staged unchanged into the guest, diffed per check
# against the committed host output.  One boot, one shared boot slot.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
SYS="$ROOT/../build/sysroot"
HERE="$ROOT/tools/tests"
OUT="$ROOT/out/E8-json"
WORK="$ROOT/out/E8-json-work"
SDK=$(xcrun --show-sdk-path)
cd "$ROOT" || exit 2
mkdir -p "$WORK"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "E8-json: low disk ($free GB)" >&2; exit 2; }

echo "E8-json: building host binaries with Apple SDK $SDK"
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -DCASE_NSJSON -fobjc-arc -framework Foundation -framework CoreFoundation \
    -lobjc -o "$WORK/d5_nsjson" "$HERE/D5-hostbin/d5foundation.m" || exit 2
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework Foundation -framework CoreFoundation -lobjc \
    -o "$WORK/e8-json-fuzz" "$HERE/E8-json-fuzz.m" || exit 2
mkdir -p "$SYS/usr/local/bin"
cp -f "$WORK/d5_nsjson" "$SYS/usr/local/bin/d5_nsjson"
cp -f "$WORK/e8-json-fuzz" "$SYS/usr/local/bin/e8-json-fuzz"
chmod 755 "$SYS/usr/local/bin/d5_nsjson" "$SYS/usr/local/bin/e8-json-fuzz"

cat > "$WORK/serial.txt" <<'EOF'
mount -uw /
/usr/local/bin/e8-json-fuzz
/usr/local/bin/d5_nsjson
echo "E8JSON-$((6*7))-DONE"
EOF

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
echo "E8 $(date +%s)" > "$COORD/$SLOT/owner"
echo "E8-json: took $SLOT, booting"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$WORK/serial.txt" \
    --stop-on 'E8JSON-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "E8-json FAIL: boot rc=$rc"; tail -10 "$OUT-run.log"; exit 1; }

tr -d '\r' < "$OUT/serial.log" | grep -aE '^(E8J:|D5P:nsjson:)' > "$WORK/guest.txt" || true

python3 - "$HERE" "$WORK" "$OUT" <<'PY' || exit 1
import sys
here, work, out = sys.argv[1:4]
guest = {}
for line in open(work + '/guest.txt', errors='replace'):
    line = line.rstrip('\n')
    parts = line.split(':', 2)
    if len(parts) < 3:
        continue
    guest.setdefault(parts[1], []).append(line)

def check(tag, refpath):
    want = [l.rstrip('\n') for l in open(refpath, errors='replace') if l.strip()]
    got = guest.get(tag, [])
    if want == got:
        print('PASS %-12s %d/%d checks' % (tag, len(got), len(want)))
        return True
    for i in range(max(len(want), len(got))):
        a = want[i] if i < len(want) else '(missing)'
        b = got[i] if i < len(got) else '(missing)'
        if a != b:
            print('FAIL %-12s check %d host=%r guest=%r' % (tag, i + 1, a, b))
            break
    return False

ok1 = check('nsjson', here + '/D5-hostbin/host/d5_nsjson.txt')
want = [l.rstrip('\n') for l in open(here + '/E8-json-fuzz.host.txt', errors='replace')
        if l.startswith('E8J:')]
got = [l for l in (open(work + '/guest.txt', errors='replace').read().splitlines())
       if l.startswith('E8J:')]
if want == got:
    print('PASS %-12s %d/%d checks' % ('json-fuzz', len(got), len(want)))
    ok2 = True
else:
    ok2 = False
    for i in range(max(len(want), len(got))):
        a = want[i] if i < len(want) else '(missing)'
        b = got[i] if i < len(got) else '(missing)'
        if a != b:
            print('FAIL %-12s check %d host=%r guest=%r' % ('json-fuzz', i + 1, a, b))
            break
sys.exit(0 if (ok1 and ok2) else 1)
PY
prc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
