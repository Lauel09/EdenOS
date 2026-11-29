#!/bin/sh
# E5 step 1 gate: SystemIO/SystemMemory readAddressSpace/writeAddressSpace.
# The in-guest test path is boot-arg gated (e5addr=1) in ACPIPlatformExpert.
# Expected values are in E5-addrspace.host.txt, each attributed to a source;
# nothing in this gate is derived from ravyn output.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/E5-addr-1}
NAME=$(basename "$OUT")
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

if [ "${E5_SKIP_BUILD:-0}" != 1 ]; then
    sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
        echo "E5-addrspace: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
fi

BOOT_SCRIPT=tools/xnu-boot.sh \
A4_QEMU_EXTRA="-uuid ${E5_UUID:-11111111-2222-3333-4444-555555555555}" \
sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --boot-args "-s e5addr=1" --fast --no-build \
    --serial-input "$ROOT/tools/tests/E5-addr-serial.txt" \
    --stop-on "E5ADDRDONE-$((6*7))" \
    --secs "${E5_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E5-addrspace: FAIL: no serial log" >&2; exit 1; }
grep -a -q 'E5ADDRBEGIN' "$log" || {
    echo "E5-addrspace: FAIL: test path did not run (no E5ADDRBEGIN)" >&2; exit 1; }

/usr/bin/python3 - "$log" "$ROOT/tools/tests/E5-addrspace.host.txt" <<'PY'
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

def num(x):
    try:
        v = int(x, 0)
        # kprintf renders IOReturn codes (0xE0000xxx) as signed ints.
        return v + (1 << 32) if v < 0 else v
    except (ValueError, TypeError): return None

def field(pattern, cast=str, default=None):
    for l in lines:
        m = re.search(pattern, l)
        if m:
            try: return cast(m.group(1))
            except (ValueError, TypeError): return default
    return default

got = {
    'pm.r1':     field(r'E5ADDR pm r1=([^ ]+)', num),
    'pm.r2':     field(r'E5ADDR pm .* r2=([^ ]+)', num),
    'pm.adv':    field(r'E5ADDR pm .* adv=(\d+)', num),
    'rtc.wr':    field(r'E5ADDR rtc wr=([^ ]+)', num),
    'rtc.rd':    field(r'E5ADDR rtc .* rd=([^ ]+)', num),
    'rtc.bcd':   field(r'E5ADDR rtc .* bcd=(\d+)', num),
    'bits.rc0':  field(r'E5ADDR bits rc=([^/]+)/', num),
    'bits.rc1':  field(r'E5ADDR bits rc=[^/]+/([^/]+)/', num),
    'bits.rc2':  field(r'E5ADDR bits rc=[^/]+/[^/]+/([^ ]+)', num),
    'bits.ok':   field(r'E5ADDR bits .* ok=(\d+)', num),
    'mem.sig':   (field(r'E5ADDR mem sig=(.*?) ok=', str, '') or '').strip(),
    'err.badspace': field(r'E5ADDR err .*?badspace=([^ ]+)', num),
    'err.badwidth': field(r'E5ADDR err .* badwidth=([^ ]+)', num),
    'err.nullval':  field(r'E5ADDR err .* nullval=([^ ]+)', num),
}
ok = True
for k in sorted(exp):
    want = exp[k]
    have = got.get(k)
    w = num(want)
    good = (w == have) if w is not None else (have == want)
    print(f"{k}: guest={have!r} expected={want!r} ->", "PASS" if good else "FAIL")
    ok = ok and good
print("E5-ADDRSPACE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
