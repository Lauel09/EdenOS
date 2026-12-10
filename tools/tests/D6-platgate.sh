#!/bin/sh
# D6 leg 2 gate: getACPITableData() returns checksum-valid raw ACPI tables.
#
# Expected facts come from the ACPI specification, never from ravyn output:
#   ACPI 2.0 section 5.2.3 - every SDT's bytes (checksum included) sum to zero.
#   Reserved signatures: "FACP" (FADT), "APIC" (MADT), "MCFG" (MCFG).
#   Minimum lengths: FADT 244 (ACPI 2.0), MADT 44 (header + LAPIC record),
#   MCFG 60 (header + 8 reserved + one 16-byte allocation structure).
# The guest logs D6PLATCACHE/D6PLATGET while configuring the platform expert.
# One foreground boot also runs the IOKit facts probe.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/D6-plat-1}
NAME=$(basename "$OUT")
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
    echo "D6-platgate: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
sh "$ROOT/tools/tests/D6-build-platprobe.sh" >> "$OUT-build.log" 2>&1 || {
    echo "D6-platgate: FAIL: probe build (see $OUT-build.log)" >&2; exit 1; }

sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$ROOT/tools/tests/D6-plat-serial.txt" \
    --stop-on "D6PLATEND-$((6*7))" \
    --secs "${D6_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "D6-platgate: FAIL: no serial log" >&2; exit 1; }
grep -a -q 'D6PLATBEGIN' "$log" || {
    echo "D6-platgate: FAIL: guest never reached single-user shell" >&2; exit 1; }

/usr/bin/python3 - "$log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8', errors='replace').read()
s = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', s)
lines = [l.strip() for l in s.splitlines()]
# ACPI spec minimum table lengths (see header of this script).
minimum = {'FACP': 244, 'APIC': 44, 'MCFG': 60}
ok = True

def found(pred):
    return next((l for l in lines if pred(l)), None)

# Never anchor with ^: serial echo carries a date/proc prefix.
cache = {}
get = {}
for l in lines:
    m = re.search(r'D6PLATCACHE (\w+) len=(\d+) csum=(\d+)', l)
    if m: cache[m.group(1)] = (int(m.group(2)), int(m.group(3)))
    m = re.search(r'D6PLATGET (\w+) (ok|missing) len=(\d+)', l)
    if m: get[m.group(1)] = (m.group(2), int(m.group(3)))

for name, minlen in minimum.items():
    c = cache.get(name)
    g = get.get(name)
    good = bool(c and c[1] == 0 and c[0] >= minlen and
                g and g[0] == 'ok' and g[1] >= minlen and g[1] == c[0])
    print(f"table {name}: cache={c} get={g} (minlen={minlen}) ->",
          "PASS" if good else "FAIL")
    ok = ok and good

# ACPI 2.0 sections 5.2.1-5.2.3: RSDP and XSDT checksum bytes make their
# bytes sum to zero.  A revision-2 RSDP is required to have an XSDT.
rsdp = found(lambda l: re.search(r'D6PLATRDSP v(\d+) csum=(\d+)', l))
xsdt = found(lambda l: re.search(r'D6PLATXSDT len=(\d+) csum=(\d+)', l))
rm = re.search(r'D6PLATRDSP v(\d+) csum=(\d+)', rsdp or '')
xm = re.search(r'D6PLATXSDT len=(\d+) csum=(\d+)', xsdt or '')
rgood = bool(rm and int(rm.group(1)) >= 2 and int(rm.group(2)) == 0)
xgood = bool(xm and int(xm.group(1)) >= 36 and int(xm.group(2)) == 0)
print("RSDP checksum:", rsdp, "->", "PASS" if rgood else "FAIL")
print("XSDT checksum:", xsdt, "->", "PASS" if xgood else "FAIL")
ok = ok and rgood and xgood

# Apple leaf kexts cast the platform to IOACPIPlatformExpert (SDK header).
cls = found(lambda l: re.search(r'D6PLATCLASS cast=(\d+)', l))
cgood = bool(cls and re.search(r'D6PLATCLASS cast=1', cls))
print("IOACPIPlatformExpert runtime cast:", cls, "->", "PASS" if cgood else "FAIL")
ok = ok and cgood

stub = found(lambda l: 'STUB 3' in l)
print("getACPITableData stub removed:", "PASS" if stub is None else f"FAIL ({stub})")
ok = ok and stub is None

nodes = [l for l in lines if 'D6PLATNODE' in l]
perr = found(lambda l: 'D6PLATERR' in l)
print(f"IOKit probe: {len(nodes)} platform nodes, error={perr} ->",
      "PASS" if nodes and perr is None else "FAIL")
ok = ok and bool(nodes) and perr is None

rc = found(lambda l: re.match(r'^D6PLATPROBE-RC=\d+$', l) is not None)
print("probe exit:", rc, "->", "PASS" if rc and rc.endswith('RC=0') else "FAIL")
ok = ok and bool(rc and rc.endswith('RC=0'))

print("D6-PLATGATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
