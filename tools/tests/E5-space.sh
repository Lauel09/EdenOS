#!/bin/sh
# E5 stretch gate (audit STUB 4): registerAddressSpaceHandler routes
# readAddressSpace/writeAddressSpace through the SDK IOACPIAddressSpaceHandler
# contract and unregisterAddressSpaceHandler restores native behaviour.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/E5-space-1}
NAME=$(basename "$OUT")
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

if [ "${E5_SKIP_BUILD:-0}" != 1 ]; then
    sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
        echo "E5-space: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
fi

sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --boot-args "-s e5space=1" --fast --no-build \
    --serial-input "$ROOT/tools/tests/E5-space-serial.txt" \
    --stop-on "E5SPACEDONE-$((6*7))" \
    --secs "${E5_SECS:-300}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E5-space: FAIL: no serial log" >&2; exit 1; }
grep -a -q 'E5SPACEBEGIN' "$log" || {
    echo "E5-space: FAIL: test path did not run (no E5SPACEBEGIN)" >&2; exit 1; }
stub=$(grep -a -c 'STUB 4' "$log" || true)
[ "$stub" = 0 ] || { echo "E5-space: FAIL: STUB 4 still present" >&2; exit 1; }

/usr/bin/python3 - "$log" "$ROOT/tools/tests/E5-space.host.txt" <<'PY'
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
        return v + (1 << 32) if v < 0 else v
    except (ValueError, TypeError): return None

line = next((l for l in lines if re.search(r'E5SPACE reg=', l)), '')
got = {}
for key, pat in {
    'reg': r'\breg=([^ ]+)', 'rd': r'\brd=([^ ]+)', 'val': r'\bval=([^ ]+)',
    'wr': r'\bwr=([^ ]+)', 'rop': r'\brop=([^ ]+)', 'wop': r'\bwop=([^ ]+)',
    'wrote': r'\bwrote=([^ ]+)', 'post': r'\bpost=([^ ]+)',
}.items():
    m = re.search(pat, line)
    got[key] = num(m.group(1)) if m else None

ok = True
for k in sorted(exp):
    want = exp[k]
    w = num(want)
    good = (w == got.get(k)) if w is not None else (got.get(k) == want)
    print(f"{k}: guest={got.get(k)!r} expected={want!r} ->", "PASS" if good else "FAIL")
    ok = ok and good
print("line:", line or None)
print("E5-SPACE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
