#!/bin/sh
# E5 stretch gate (audit STUB 8): acquireGlobalLock/releaseGlobalLock use the
# real FACS hardware semaphore instead of returning a fake token.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/E5-lock-1}
NAME=$(basename "$OUT")
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

if [ "${E5_SKIP_BUILD:-0}" != 1 ]; then
    sh "$ROOT/tools/tests/D6-build-ioacpi.sh" > "$OUT-build.log" 2>&1 || {
        echo "E5-lock: FAIL: kext build (see $OUT-build.log)" >&2; exit 1; }
fi

sh "$ROOT/tools/tests/D6-runboot.sh" "$NAME" \
    --boot-args "-s e5lock=1" --fast --no-build \
    --serial-input "$ROOT/tools/tests/E5-lock-serial.txt" \
    --stop-on "E5LOCKDONE-$((6*7))" \
    --secs "${E5_SECS:-300}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E5-lock: FAIL: no serial log" >&2; exit 1; }
grep -a -q 'E5LOCKBEGIN' "$log" || {
    echo "E5-lock: FAIL: test path did not run (no E5LOCKBEGIN)" >&2; exit 1; }
grep -a -q 'facs=0x0' "$log" && {
    echo "E5-lock: FAIL: firmware did not provide a FACS address" >&2; exit 1; }

/usr/bin/python3 - "$log" "$ROOT/tools/tests/E5-lock.host.txt" <<'PY'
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

line = next((l for l in lines if re.search(r'E5LOCK acquire=', l)), '')
got = {}
for key in ('acquire', 'token', 'owned', 'second', 'owned2', 'release',
            'cleared', 'reacq', 'stale', 'final'):
    m = re.search(r'\b%s=([^ ]+)' % key, line)
    got[key] = num(m.group(1)) if m else None

ok = True
for k in sorted(exp):
    want = exp[k]
    w = num(want)
    good = (w == got.get(k)) if w is not None else (got.get(k) == want)
    print(f"{k}: guest={got.get(k)!r} expected={want!r} ->", "PASS" if good else "FAIL")
    ok = ok and good
print("line:", line or None)
print("E5-LOCK:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
