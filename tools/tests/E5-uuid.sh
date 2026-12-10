#!/bin/sh
# E5 step 2 gate: IOPlatformUUID from SMBIOS type 1, published as XNU does.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/E5-uuid-1}
NAME=$(basename "$OUT")
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
UUID=${E5_UUID:-11111111-2222-3333-4444-555555555555}
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

if [ "${E5_SKIP_BUILD:-0}" != 1 ]; then
    sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
        echo "E5-uuid: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
    sh "$ROOT/tools/tests/E5-build-uuidprobe.sh" >> "$OUT-build.log" 2>&1 || {
        echo "E5-uuid: FAIL: probe build (see $OUT-build.log)" >&2; exit 1; }
fi

BOOT_SCRIPT=tools/xnu-boot.sh A4_QEMU_EXTRA="-uuid $UUID" \
sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --boot-args "-s e5uuid=1" --fast --no-build \
    --serial-input "$ROOT/tools/tests/E5-uuid-serial.txt" \
    --stop-on "E5UUIDDONE-$((6*7))" \
    --secs "${E5_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E5-uuid: FAIL: no serial log" >&2; exit 1; }
grep -a -q 'E5UUIDBEGIN' "$log" || {
    echo "E5-uuid: FAIL: UUID publication path did not run" >&2; exit 1; }

/usr/bin/python3 - "$log" "$ROOT/tools/tests/E5-uuid.host.txt" "$UUID" <<'PY'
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
fixture = sys.argv[3]

def grab(pat):
    for l in lines:
        m = re.search(pat, l)
        if m: return m.group(1)
    return None

checks = {}
checks['smbios'] = bool(grab(r'E5UUID smbios (v\d table=0x[0-9a-f]+ len=\d+)'))
kuuid = grab(r'E5UUID uuid=([0-9a-f-]{36})')
checks['kernel-uuid'] = kuuid == fixture
node = grab(r'E5UUID node=(\S+) prop=')
prop = grab(r'E5UUID node=\S+ prop=([0-9a-f-]{36})')
checks['platform-property'] = bool(node and node != 'none' and prop == fixture)
resource = grab(r'E5UUID resource=([0-9a-f-]{36})')
checks['ioresources'] = resource == fixture
published = None
for l in lines:
    if 'E5UUID published ' in l:
        published = l.split('E5UUID published ', 1)[1]
        break
checks['publication'] = published == exp.get('published')
checks['probe-exit'] = any(l.endswith('E5UUIDPROBE-RC=0') for l in lines)

ok = True
for k, good in checks.items():
    print(f"{k}: ->", "PASS" if good else "FAIL")
    ok = ok and good
print(f"uuid fixture: guest={kuuid!r} expected={fixture!r}")
print("E5-UUID:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
