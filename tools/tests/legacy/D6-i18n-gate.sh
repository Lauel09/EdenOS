#!/bin/sh
# D6 item 2 gate: the Citrus esdb/csmapper data is staged at Apple's exact
# /usr/share/i18n path.  One boot compares the guest's top-level and first-level
# listings against the host Mac (ground truth #3: the host itself).  Markers use
# $((6*7)) so the echoed command line cannot satisfy --stop-on.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D6-i18n
SERIAL=$ROOT/out/D6-i18n.serial.txt
NAME=D6-i18n
cd "$ROOT" || exit 1
mkdir -p "$OUT"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    rm -rf "$ROOT"/out/D6-*/root.img "$ROOT"/out/D6-*/vars.fd \
          "$ROOT"/out/D6-*/fat "$ROOT"/out/D6-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then sleep 300; fi

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
stty -echo 2>/dev/null || true
echo D6I18$((6*7))B0
sleep 1
ls /usr/share/i18n 2>&1; echo D6I18$((6*7))E0:$?
echo D6I18$((6*7))B1
sleep 1
ls /usr/share/i18n/esdb 2>&1; echo D6I18$((6*7))E1:$?
echo D6I18$((6*7))B2
sleep 1
ls /usr/share/i18n/csmapper 2>&1; echo D6I18$((6*7))E2:$?
echo D6I18$((6*7))DONE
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
printf '%s %s i18n\n' "$$" "$(date +%s)" > "$COORD/$slot/owner"
echo "D6 i18n: took $slot, booting"

if ! sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D6I1842DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "D6 i18n FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
cleanup
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" <<'PY'
import os, re, sys
serial, = sys.argv[1:]
data = open(serial, errors='replace').read().replace('\r', '')
data = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', data)
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r'D6I1842B(\d+)', data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r'D6I1842E(\d+):(\d+)', data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None: continue
    pend, rc = end
    chunk = data[start + len('D6I1842B%d' % idx):pend]
    keep = []
    for raw in chunk.split('\n'):
        s = raw.strip()
        if not s: continue
        if ('D6I18' in s or '6*7' in s or 'echo ' in s
                or re.match(r'^(ls|sleep|mount|stty)\b', s)
                or s.startswith('# ') or s.startswith('((')):
            continue
        s = re.sub(r'^.*?(?:echo|#)\s*', '', s).strip()
        if s: keep.append(s)
    # BSD ls fills columns with tabs/spaces on a serial console; tokenize.
    blocks[idx] = ([tok for line in keep for tok in line.split()], rc)

fail = 0
for idx, rel in ((0, ''), (1, 'esdb'), (2, 'csmapper')):
    host = sorted(os.listdir(os.path.join('/usr/share/i18n', rel)))
    guest, rc = blocks.get(idx, ([], -1))
    # Keep the ordered subsequence of guest lines that belong to the host
    # listing, then require it to equal the whole host listing (sorted).
    got = sorted([g for g in guest if g in host])
    ok = rc == 0 and got == host
    print('%-10s %-4s guest=%d host=%d%s' % (
        rel or '/usr/share/i18n', 'PASS' if ok else 'FAIL',
        len(got), len(host), '' if ok else ' guest=%r host=%r rc=%d' % (got[:40], host[:40], rc)))
    if not ok: fail += 1
print()
if fail:
    print('D6-I18N: FAIL (%d checks failed)' % fail); sys.exit(1)
print('D6-I18N: PASS (out/D6-i18n)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
