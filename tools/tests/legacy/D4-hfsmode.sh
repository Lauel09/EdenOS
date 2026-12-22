#!/bin/sh
# D4 item 1 gate: staged symlinks carry Apple's POSIX mode. Apple's HFS+
# preserves the symlink's lstat mode (host probe D4-hfsmode.host.txt: ln -s
# under umask 022 = 0120755, unchanged through an hdiutil HFS+ image).
# One boot stats the staged /etc, /var and /tmp symlinks in the guest and
# compares each (mode,name) against the committed host output.
# Markers use $((6*7)) so the echoed command line cannot satisfy --stop-on.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D4-hfsmode
SERIAL=$ROOT/out/D4-hfsmode.serial.txt
NAME=D4-hfsmode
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
echo D4HK$((6*7))B0
sleep 1
stat -f "D4HK$((6*7))S %p %N" /etc /var /tmp
echo D4HK$((6*7))E0:$?
echo D4HK$((6*7))DONE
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
printf '%s %s hfsmode\n' "$$" "$(date +%s)" > "$COORD/$slot/owner"
echo "D4 hfsmode: took $slot, booting"

if ! sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D4HK42DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "D4 hfsmode FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
cleanup
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$ROOT/tools/tests/D4-hfsmode.host.txt" <<'PY'
import re, sys
serial, hostfile = sys.argv[1:]
data = open(serial, errors='replace').read().replace('\r', '')
data = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', data)
# Guest stat lines: D4HK42S <mode> <path>
guest = {}
for m in re.finditer(r'D4HK42S\s+(\d+)\s+(\S+)', data):
    guest[m.group(2).rstrip('/')] = m.group(1)
# Host ground truth: name host_ln_s hdiutil_image
host = {}
for line in open(hostfile):
    line = line.strip()
    if not line or line.startswith('#') or line.startswith('name '):
        continue
    parts = line.split()
    if len(parts) >= 2:
        host['/' + parts[0]] = parts[2]  # hdiutil-image mode is the Apple value
fail = 0
for path in sorted(host):
    want = host[path]
    got = guest.get(path)
    ok = got == want
    print('%-6s %-4s guest=%s host=%s' % (
        path, 'PASS' if ok else 'FAIL', got, want))
    if not ok: fail += 1
print()
if fail:
    print('D4-HFSMODE: FAIL (%d checks failed)' % fail); sys.exit(1)
print('D4-HFSMODE: PASS (out/D4-hfsmode)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
