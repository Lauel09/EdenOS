#!/bin/sh
# E8 step 3 gate: D5 nsdata probe + E8 base64 fuzz probe, built on the host
# with Apple's SDK and staged unchanged; per-check diff against host output.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
SYS="$ROOT/../build/sysroot"
HERE="$ROOT/tools/tests"
OUT="$ROOT/out/E8-b64"
WORK="$ROOT/out/E8-b64-work"
SDK=$(xcrun --show-sdk-path)
cd "$ROOT" || exit 2
mkdir -p "$WORK"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "E8-b64: low disk ($free GB)" >&2; exit 2; }

echo "E8-b64: building host binaries with Apple SDK $SDK"
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -DCASE_NSDATA -fobjc-arc -framework Foundation -framework CoreFoundation \
    -lobjc -o "$WORK/d5_nsdata" "$HERE/D5-hostbin/d5foundation.m" || exit 2
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework Foundation -framework CoreFoundation -lobjc \
    -o "$WORK/e8-base64-fuzz" "$HERE/E8-base64-fuzz.m" || exit 2
mkdir -p "$SYS/usr/local/bin"
cp -f "$WORK/d5_nsdata" "$SYS/usr/local/bin/d5_nsdata"
cp -f "$WORK/e8-base64-fuzz" "$SYS/usr/local/bin/e8-base64-fuzz"
chmod 755 "$SYS/usr/local/bin/d5_nsdata" "$SYS/usr/local/bin/e8-base64-fuzz"

cat > "$WORK/serial.txt" <<'EOF'
mount -uw /
/usr/local/bin/e8-base64-fuzz
/usr/local/bin/d5_nsdata
echo "E8B64-$((6*7))-DONE"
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
echo "E8-b64: took $SLOT, booting"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$WORK/serial.txt" \
    --stop-on 'E8B64-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "E8-b64 FAIL: boot rc=$rc"; tail -10 "$OUT-run.log"; exit 1; }

tr -d '\r' < "$OUT/serial.log" | grep -aE '^(E8B:|D5P:nsdata:)' > "$WORK/guest.txt" || true

python3 - "$HERE" "$WORK" <<'PY' || exit 1
import sys
here, work = sys.argv[1:3]
guest = [l.rstrip('\n') for l in open(work + '/guest.txt', errors='replace')]
want_ns = [l.rstrip('\n') for l in open(here + '/D5-hostbin/host/d5_nsdata.txt', errors='replace') if l.strip()]
got_ns = [l for l in guest if l.startswith('D5P:nsdata:')]
want_b = [l.rstrip('\n') for l in open(here + '/E8-base64-fuzz.host.txt', errors='replace') if l.startswith('E8B:')]
got_b = [l for l in guest if l.startswith('E8B:')]

def report(tag, want, got):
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

ok1 = report('nsdata', want_ns, got_ns)
ok2 = report('base64-fuzz', want_b, got_b)
sys.exit(0 if (ok1 and ok2) else 1)
PY
prc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
