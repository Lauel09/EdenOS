#!/bin/sh
# D4 item 2 gate: SkyLight is staged only at Apple's PrivateFrameworks path.
# Host ground truth in tools/tests/D4-privfw.host.txt:
#   - host SkyLight is a PrivateFramework (ls /System/Library/PrivateFrameworks)
#   - host has no System/Library/Frameworks/SkyLight.framework
#   - SDK SkyLight.tbd install-name == the staged dylib's LC_ID_DYLIB
# One plain-xnu-boot.sh boot lists the guest trees; per-check comparison below.
# Markers use $((6*7)) so the echoed command line cannot satisfy --stop-on.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D4-privfw
SERIAL=$ROOT/out/D4-privfw.serial.txt
cd "$ROOT" || exit 1
mkdir -p "$OUT"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    rm -rf "$ROOT"/out/D4-*/root.img "$ROOT"/out/D4-*/vars.fd \
          "$ROOT"/out/D4-*/fat "$ROOT"/out/D4-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then sleep 300; fi

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
stty -echo 2>/dev/null || true
echo D4PF$((6*7))B0
ls /System/Library/PrivateFrameworks; echo D4PF$((6*7))E0:$?
echo D4PF$((6*7))B1
ls /System/Library/PrivateFrameworks/SkyLight.framework; echo D4PF$((6*7))E1:$?
echo D4PF$((6*7))B2
ls /System/Library/Frameworks; echo D4PF$((6*7))E2:$?
echo D4PF$((6*7))DONE
EOF

slot=""
cleanup() {
    if [ -n "$slot" ]; then
        rm -f "$COORD/$slot/owner" 2>/dev/null || true
        rmdir "$COORD/$slot" 2>/dev/null || true
        slot=""
    fi
}
trap cleanup EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=bootslot.3; break; fi
    sleep 20
done
printf '%s %s privfw\n' "$$" "$(date +%s)" > "$COORD/$slot/owner"
echo "D4 privfw: took $slot, booting"

if ! sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D4PF42DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "D4 privfw FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
cleanup
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$ROOT/tools/tests/D4-privfw.host.txt" <<'PY'
import re, sys
serial, hostfile = sys.argv[1:]
data = open(serial, errors='replace').read().replace('\r', '')
data = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', data)
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r'D4PF42B(\d+)', data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r'D4PF42E(\d+):(\d+)', data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None: continue
    pend, rc = end
    chunk = data[start + len('D4PF42B%d' % idx):pend]
    keep = []
    for raw in chunk.split('\n'):
        s = raw.strip()
        if not s: continue
        if ('D4PF' in s or '6*7' in s or 'echo ' in s
                or re.match(r'^(ls|sleep|mount|stty)\b', s)
                or s.startswith('((')):
            continue
        keep.append(s)
    blocks[idx] = ([tok for line in keep for tok in line.split()], rc)

host = {}
for line in open(hostfile):
    line = line.strip()
    if not line or line.startswith('#') or '=' not in line:
        continue
    k, v = line.split('=', 1)
    host[k] = v
fail = 0
def check(name, ok, detail):
    global fail
    print('%-28s %-4s %s' % (name, 'PASS' if ok else 'FAIL', detail))
    if not ok: fail += 1

priv, rc0 = blocks.get(0, ([], -1))
check('privatefw has SkyLight', rc0 == 0 and 'SkyLight.framework' in priv,
      'guest listing has SkyLight.framework=%s rc=%d' % (
          'SkyLight.framework' in priv, rc0))
want = host['skylight_contents'].split(',')
got, rc1 = blocks.get(1, ([], -1))
check('SkyLight.framework contents', rc1 == 0 and sorted(got) == sorted(want),
      'guest=%s host=%s rc=%d' % (sorted(got), sorted(want), rc1))
fws, rc2 = blocks.get(2, ([], -1))
check('Frameworks has no SkyLight', rc2 == 0 and 'SkyLight.framework' not in fws,
      'guest Frameworks has SkyLight.framework=%s rc=%d' % (
          'SkyLight.framework' in fws, rc2))
check('install name == SDK tbd',
      host.get('sdk_install_name') == host.get('guest_install_name'),
      'sdk=%s guest=%s' % (host.get('sdk_install_name'), host.get('guest_install_name')))
print()
if fail:
    print('D4-PRIVFW: FAIL (%d checks failed)' % fail); sys.exit(1)
print('D4-PRIVFW: PASS (out/D4-privfw)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
