#!/bin/sh
# E5 step 3 gate: register a power-button fixed event and GPE 0 through the
# SDK's event-source-index contract, then let QEMU inject a real power-button
# SCI (HMP system_powerdown) and verify delivery and W1C status clearing.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/E5-gpe-1}
NAME=$(basename "$OUT")
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos

# --checkpoint makes xnu-boot.sh open its human monitor socket; the helper
# below uses it to inject an ACPI power button while the boot runs.  No
# gdbstub is involved, so no shared gdb lock is needed.
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

if [ "${E5_SKIP_BUILD:-0}" != 1 ]; then
    sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
        echo "E5-gpe: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
fi

# Host-side QMP injector: wait for the guest's ready marker, then ask QEMU
# to inject the ACPI power button (HMP system_powerdown).  The boot itself
# runs in the foreground; this short helper is reaped before the gate exits.
python3 -I - "$ROOT/$OUT/monitor.sock" "$ROOT/$OUT/serial.log" "$ROOT/$OUT-done" <<'PY' > "$OUT-inject.log" 2>&1 &
import os, socket, sys, time
sockpath, logpath, doneflag = sys.argv[1:4]
print("e5-gpe injector start", time.time(), sockpath, flush=True)
# A shared boot slot can be busy for minutes; keep waiting until the boot
# script finishes (doneflag) rather than giving up before QEMU starts.
deadline = time.time() + 1200
sock = None
attempts = 0
while time.time() < deadline and not os.path.exists(doneflag):
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(sockpath)
        print("e5-gpe monitor connected", time.time(), flush=True)
        break
    except OSError as e:
        sock = None
        attempts += 1
        if attempts % 200 == 0:
            print("e5-gpe connect retries", attempts, str(e), flush=True)
        time.sleep(0.25)
if sock is None:
    sys.exit("e5-gpe: no QEMU monitor socket")
while time.time() < deadline and not os.path.exists(doneflag):
    try:
        if b"E5GPE ready " in open(logpath, "rb").read():
            break
    except OSError:
        pass
    time.sleep(0.25)
else:
    sys.exit("e5-gpe: guest never became ready")
print("e5-gpe guest ready", time.time(), flush=True)
sock.settimeout(2.0)
time.sleep(1)
sock.sendall(b"system_powerdown\n")
print("e5-gpe system_powerdown sent", time.time(), flush=True)
time.sleep(2)
try:
    print("monitor reply:", repr(sock.recv(8192)))
except Exception as e:
    print("monitor reply error:", e)
sock.close()
PY
injector=$!

sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --checkpoint e5gpe --checkpoint-after "E5GPESHELL" \
    --boot-args "-s e5gpe=1" --fast --no-build \
    --serial-input "$ROOT/tools/tests/E5-gpe-serial.txt" \
    --stop-on "E5GPE delivered fixed=2" \
    --secs "${E5_SECS:-300}" --out "$OUT" > "$OUT-run.log" 2>&1 || true
: > "$OUT-done"
wait "$injector" || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E5-gpe: FAIL: no serial log" >&2; exit 1; }

/usr/bin/python3 - "$log" "$ROOT/tools/tests/E5-gpe.host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8', errors='replace').read()
s = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', s)
lines = [l.strip() for l in s.splitlines()]
exp = {}
for l in open(sys.argv[2]):
    l = l.strip()
    if l and not l.startswith('#') and '=' in l:
        k, v = l.split('=', 1)
        exp[k.strip()] = v.strip()

def grab(pat):
    for l in lines:
        m = re.search(pat, l)
        if m: return m.group(1)
    return None

stub = next((l for l in lines if 'STUB 1' in l or 'STUB 2' in l), None)
ready = next((l for l in lines if 'E5GPE ready ' in l), '')
fadt = next((l for l in lines if 'E5GPE fadt ' in l), '')
handler = next((l for l in lines if 'E5GPE sci-handler ' in l), '')
delivery = next((l for l in lines if 'E5GPE delivered fixed=' in l), '')
cleared = next((l for l in lines if 'E5GPE cleared fixed=' in l), '')
def field(line, key):
    m = re.search(r'\b%s=([0-9a-fx]+)' % re.escape(key), line)
    return m.group(1) if m else None

checks = {
    'stubs-removed': stub is None,
    'fadt-parsed': fadt.startswith('[ACPI PE] E5GPE fadt ') and
                   field(fadt, 'sci') not in (None, '0'),
    'ready': bool(ready),
    'fixed-index': field(ready, 'index') == exp['fixed.index'],
    'fixed-event': field(ready, 'fixed') == exp['fixed.event'],
    'gpe-index': field(ready, 'gpeindex') == exp['gpe.index'],
    'pm1-enabled': bool(field(ready, 'pm1en')) and
                   int(field(ready, 'pm1en'), 16) & (1 << 8) != 0,
    'sci-handler': handler.startswith('[ACPI PE] E5GPE sci-handler ') and
                   field(handler, 'source') == field(fadt, 'sci'),
    'delivered': field(delivery, 'fixed') == exp['delivered.fixed'],
    'delivery-index': field(delivery, 'index') == exp['fixed.index'],
    'delivery-status': bool(field(delivery, 'sts')) and
                       int(field(delivery, 'sts'), 16) & (1 << 8) != 0,
    'w1c-cleared': field(cleared, 'fixed') == exp['fixed.event'] and
                   field(cleared, 'bit') == exp['w1c.bit'],
}
for k, good in checks.items():
    extra = f" ({stub})" if k == 'stubs-removed' and not good else ""
    print(f"{k}: ->", "PASS" if good else "FAIL" + extra)
print("fadt line:", fadt or None)
print("ready line:", ready or None)
print("handler line:", handler or None)
print("delivery line:", delivery or None)
print("cleared line:", cleared or None)
print("injector:", open(sys.argv[1].replace('/serial.log', '-inject.log')).read().strip()[:200]
      if __import__('os').path.exists(sys.argv[1].replace('/serial.log', '-inject.log')) else None)
ok = all(checks.values())
print("E5-GPE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
