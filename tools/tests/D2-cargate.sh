#!/bin/sh
# D2 gate, step 1: guest BOM/CAR rendition dump must match Apple's
# assetutil -I facts (name, idiom, scale, appearance, size, pixel format)
# for three unmodified host Assets.car files, check by check.
#
# Usage: sh tools/tests/D2-cargate.sh [out/D2-car-N]
# Uses C1-runboot.sh, which takes and releases a shared bootslot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D2-car-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
HOST=$ROOT/tools/tests/D2-car.host.txt
mkdir -p "$OUT" "$TMP/D2"
fail() { echo "D2-cargate: FAIL: $*" >&2; exit 1; }

sh "$ROOT/tools/tests/D2-build-carappkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-carprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest probe build"; }

[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

cat > "$TMP/D2/car-serial.txt" <<'EOF'
echo D2CAR-BEGIN
/sbin/mount_hfs -o update /dev/disk1s1 /
/usr/local/bin/D2-carprobe dump c0 /usr/local/bin/D2data/gamecontroller.car c1 /usr/local/bin/D2data/automator.car c2 /usr/local/bin/D2data/accessibility.car; echo D2CAR-RC=$?
echo D2CAR-DONE-$((6*7))
EOF

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$TMP/D2/car-serial.txt" \
    --stop-on "D2CAR-DONE-$((6*7))" --secs "${D2_SECS:-900}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D2CAR-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D2CAR-RC=0' "$log" || fail "guest probe exited nonzero"
grep -a -q 'D2CAR-DONE-' "$log" || fail "guest probe incomplete"

python3 - "$HOST" "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys, re, collections
def facts(path):
    out=collections.Counter()
    for line in open(path,errors='replace'):
        i=line.find('D2R ')
        if i < 0: continue
        # QEMU serial echo may splice characters; keep the fact body only.
        body=line[i:].strip().replace('\r','')
        out[body]+=1
    return out
h=facts(sys.argv[1]); g=facts(sys.argv[2])
report=open(sys.argv[3],'w')
diffs=[]
for key in sorted(set(h)|set(g)):
    if h[key] != g[key]:
        diffs.append('%s host=%d guest=%d' % (key,h[key],g[key]))
report.write('checked %d host facts, %d guest facts\n' % (sum(h.values()),sum(g.values())))
for d in diffs: report.write('DIFF '+d+'\n')
report.close()
print('D2-cargate: checked %d host facts' % sum(h.values()))
if diffs:
    for d in diffs[:25]: print('D2-cargate: '+d,file=sys.stderr)
    sys.exit(1)
PY

echo "D2-cargate: PASS (all rendition facts match host; out=$OUT)"
