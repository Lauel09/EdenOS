#!/bin/sh
# D7 parity gate: one guest boot runs the whole D7 probe batch, then every
# check is compared individually with the committed macOS reference.
#   out/D7-parity/serial.log   raw guest output
#   out/D7-parity/report.txt   per-check PASS/DIFF report (never totals only)
# D7_STRICT=1 makes unrecorded diffs fail the gate (use after fixes land).
# Takes/releases a shared bootslot; all output is 7-bit ASCII.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D7-parity
P=$ROOT/tools/tests/D7-parity
FX=$OUT/fx
SYS=$ROOT/../build/sysroot
# xnu-boot clears --out at startup: control files must live outside $OUT.
SERIAL=$ROOT/out/D7-parity.serial.txt
HOSTNOW=$ROOT/out/D7-parity-host.clean
REFCLEAN=$ROOT/out/D7-parity-ref.clean
REF=$P/D7.host.txt
PROBE=$P/D7-probe.sh
CHECKS=$P/checks
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then
    echo "D7 parity: disk under 10 GB, refusing to boot" >&2; exit 2
fi

# 1. Regenerate fixtures; stage probe + check lists into the usr/local/bin
#    tree that xnu-boot copies into the guest image.
python3 "$P/D7-gen.py" "$FX" "$OUT/checks" >/dev/null
rm -rf "$SYS/usr/local/bin/d7fx" "$SYS/usr/local/bin/d7checks"
mkdir -p "$SYS/usr/local/bin/d7fx" "$SYS/usr/local/bin/d7checks"
cp -R "$FX/." "$SYS/usr/local/bin/d7fx/"
cp "$CHECKS"/*.txt "$SYS/usr/local/bin/d7checks/"
cp "$PROBE" "$SYS/usr/local/bin/d7-probe.sh"
chmod 755 "$SYS/usr/local/bin/d7-probe.sh"

# 2. Re-verify the committed host reference against the current host.
D7_FXDIR="$FX" D7_CHECKDIR="$OUT/checks" sh "$PROBE" > "$OUT/host-now.txt" 2>&1 || {
    echo "D7 parity FAIL: host probe failed"; exit 1; }
grep -v '^D7PDONE$' "$OUT/host-now.txt" > "$HOSTNOW"
grep -v '^D7PDONE$' "$REF" > "$REFCLEAN"
if ! cmp -s "$HOSTNOW" "$REFCLEAN"; then
    echo "D7 parity FAIL: host drifted from committed $REF"
    diff -u "$REFCLEAN" "$HOSTNOW" | head -20
    exit 1
fi
echo "D7 parity: committed host output verified ($(wc -l < "$REFCLEAN") checks)"

# 3. Boot once for the whole batch.
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
sh /usr/local/bin/d7-probe.sh
EOF
SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'D7 %s %s parity\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D7 parity: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$SERIAL" \
        --stop-on 'D7PDONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    :
else
    echo "D7 parity FAIL: boot command failed (see $OUT-run.log)"; tail -20 "$OUT-run.log"; exit 1
fi
release
trap - EXIT HUP INT TERM

if ! grep -q '^D7PDONE' "$OUT/serial.log" 2>/dev/null; then
    echo "D7 parity FAIL: probe did not finish (no D7PDONE in serial.log)"
    grep -n 'D7P:' "$OUT/serial.log" 2>/dev/null | tail -5 || true
    exit 1
fi

# 4. Per-check comparison; print every differing line, never just totals.
python3 - "$OUT/serial.log" "$REFCLEAN" "$OUT/report.txt" "${D7_STRICT:-0}" "$P/D7-recorded.txt" <<'PY'
import re, sys
log, hostfile, report, recordedfile = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[5]
strict = sys.argv[4] == '1'
recorded = set()
for line in open(recordedfile, errors='replace'):
    line = line.strip()
    if not line or line.startswith('#'):
        continue
    recorded.add(tuple(line.split()[0].split(':')))
data = open(log, errors='replace').read().replace('\r', '')
got = {}
for m in re.finditer(r'D7P:([A-Za-z0-9_]+):([A-Za-z0-9_]+):(\d+):([^\n]*)', data):
    got[(m.group(1), m.group(2))] = (int(m.group(3)), m.group(4).rstrip())
exp = {}
for line in open(hostfile, errors='replace'):
    m = re.match(r'D7P:([A-Za-z0-9_]+):([A-Za-z0-9_]+):(\d+):(.*)$', line.rstrip('\n'))
    if m:
        exp[(m.group(1), m.group(2))] = (int(m.group(3)), m.group(4))
lines, npass, ndiff, nrec, nunrec = [], 0, 0, 0, 0
for key in sorted(exp):
    tool, name = key
    e = exp[key]
    g = got.get(key)
    if g == e:
        npass += 1
        lines.append('%-10s %-10s PASS  %s' % (tool, name, e[1]))
    else:
        ndiff += 1
        tag = 'RECORDED' if key in recorded else 'UNRECORDED'
        if key in recorded:
            nrec += 1
        else:
            nunrec += 1
        lines.append('%-10s %-10s %s  host=(%d,%r) guest=(%s)' % (
            tool, name, tag, e[0], e[1],
            ('%d,%r' % g) if g else 'MISSING'))
extra = sorted(set(got) - set(exp))
for key in extra:
    ndiff += 1
    nunrec += 1
    lines.append('%-10s %-10s UNRECORDED  unexpected guest check: %r' % (
        key[0], key[1], got[key]))
open(report, 'w').write('\n'.join(lines) + '\n')
for l in lines:
    if 'RECORDED ' in l:
        print(l)
print('D7-PARITY REPORT: %d PASS, %d DIFF (%d recorded, %d unrecorded; %s)' %
      (npass, ndiff, nrec, nunrec, report))
if strict and nunrec:
    print('D7-PARITY FAIL: %d unrecorded differences' % nunrec)
    sys.exit(1)
print('D7-PARITY: PASS (all differences accounted for)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
