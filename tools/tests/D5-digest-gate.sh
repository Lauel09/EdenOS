#!/bin/sh
# D5 item 3 (stretch) gate: shasum(1), the only other digest tool the guest
# ships, is byte-identical to Apple's /usr/bin/shasum on the same fixture set
# as the md5 gate (0-byte, 1-byte, text, 1 MiB, SHA-1/256/512, -b, stdin).
# cksum, sum, base64 and openssl dgst are NOT shipped in the guest sysroot;
# that gap is reported in Docs/handoff/D5.md, not silently ignored.
#
# Takes/releases a shared bootslot.  Marker 'D5DONE' is not in the typed
# command line (COMMON.md section 4).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D5-digest
SERIAL=$ROOT/out/D5-digest.serial.txt
FX=$ROOT/out/D5-md5.fx
SYS=$ROOT/../build/sysroot
REF=$ROOT/tools/tests/D5-digest.host.txt
PROBE=$ROOT/tools/tests/D5-digest-probe.sh
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/D5-*/root.img "$ROOT"/out/D5-*/vars.fd \
          "$ROOT"/out/D5-*/fat "$ROOT"/out/D5-*/root 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then
    echo "D5 digest: disk under 10 GB, refusing to boot" >&2; exit 2
fi

# Fixtures (same bytes as the md5 gate), staged under usr/local/bin.
rm -rf "$FX" "$SYS/usr/local/bin/d5fx"
mkdir -p "$FX/d5fx" "$SYS/usr/local/bin/d5fx"
python3 - "$FX/d5fx" <<'PY'
import os, sys
d = sys.argv[1]
open(os.path.join(d, 'empty'), 'wb').close()
open(os.path.join(d, 'one'), 'wb').write(b'a')
open(os.path.join(d, 'txt'), 'wb').write(b'hello ravyn world\n')
for n in (55, 56, 57, 63, 64, 65, 1000):
    open(os.path.join(d, 's%d' % n), 'wb').write(
        bytes((i * 7 + 3) & 0xff for i in range(n)))
open(os.path.join(d, '1m'), 'wb').write(
    bytes((i * 31 + 7) & 0xff for i in range(1024 * 1024)))
PY
cp -R "$FX/d5fx/." "$SYS/usr/local/bin/d5fx/"
cp "$PROBE" "$SYS/usr/local/bin/d5-digest-probe.sh"
chmod 755 "$SYS/usr/local/bin/d5-digest-probe.sh"

# Host ground truth: same probe script, host shasum, host fixtures.
D5_FXDIR="$FX" sh "$PROBE" 2>&1 | grep '^D5:' > "$OUT.host-now"
grep '^D5:' "$REF" > "$OUT.host-ref"
if ! cmp -s "$OUT.host-now" "$OUT.host-ref"; then
    echo "D5 digest FAIL: host no longer matches committed $REF"
    diff -u "$OUT.host-ref" "$OUT.host-now" | head -20
    exit 1
fi
echo "D5 digest: committed host output verified"

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
sh /usr/local/bin/d5-digest-probe.sh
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
printf 'D5 %s %s digest-gate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D5 digest: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D5DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    :
else
    echo "D5 digest FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
release
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$OUT.host-ref" <<'PY'
import re, sys
log, hostfile = sys.argv[1:3]
data = open(log, errors='replace').read().replace('\r', '')
got = {m.group(1): (int(m.group(2)), m.group(3).rstrip())
       for m in re.finditer(r'D5:([A-Za-z0-9_]+):(\d+):([^\n]*)', data)}
exp = {}
for line in open(hostfile, errors='replace'):
    m = re.match(r'D5:([A-Za-z0-9_]+):(\d+):(.*)$', line.rstrip('\n'))
    if m: exp[m.group(1)] = (int(m.group(2)), m.group(3))
fail = 0
for name in exp:
    if got.get(name) == exp[name]:
        print('%-11s PASS  %s' % (name, exp[name][1]))
    else:
        print('%-11s DIFF  host=%r guest=%r' % (name, exp[name], got.get(name)))
        fail += 1
if fail:
    print('D5-DIGEST-GATE: FAIL (%d checks differ)' % fail); sys.exit(1)
print('D5-DIGEST-GATE: PASS (%d checks byte-identical to host)' % len(exp))
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
