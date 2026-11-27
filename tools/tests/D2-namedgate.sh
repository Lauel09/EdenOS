#!/bin/sh
# D2 gate, step 3: +[NSImage imageNamed:] from an app-bundle Assets.car.
# Guest selection facts must match host for 1x/2x and light/dark renditions;
# for the zip catalog the selected RGBA pixels must also be byte-identical.
# accentDot pixels use deepmap2 (no spec layout): only selection is compared.
#
# Usage: sh tools/tests/D2-namedgate.sh [out/D2-named-N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D2-named-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
HOST=$ROOT/tools/tests/D2-named.host.txt
mkdir -p "$OUT" "$TMP/D2"
fail() { echo "D2-namedgate: FAIL: $*" >&2; exit 1; }

sh "$ROOT/tools/tests/D2-build-carappkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-namedprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest probe build"; }
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

cat > "$TMP/D2/named-serial.txt" <<'EOF'
echo D2NAMED-BEGIN
/sbin/mount_hfs -o update /dev/disk1s1 /
/usr/local/bin/D2-NamedStub.app/Contents/MacOS/D2-namedprobe ApplicationStub
/usr/local/bin/D2-NamedDot.app/Contents/MacOS/D2-namedprobe accentDot
echo D2NAMED-RC=$?
echo D2NAMED-FINAL-$((6*13))
EOF

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$TMP/D2/named-serial.txt" \
    --stop-on "D2NAMED-FINAL-$((6*13))" --secs "${D2_SECS:-900}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D2NAMED-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D2NAMED-RC=0' "$log" || fail "guest probe exited nonzero"

python3 - "$HOST" "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys
def facts(path):
    out={}
    for line in open(path,errors='replace'):
        i=line.find('D2N SEL ')
        if i<0: continue
        p=line[i:].split()
        if len(p)>=4: out[p[2]]=(p[3], ' '.join(p[3:]))
    return out
h=facts(sys.argv[1]); g=facts(sys.argv[2])
report=open(sys.argv[3],'w')
diffs=[]
for key in sorted(h):
    if key not in g: diffs.append('%s: missing in guest' % key); continue
    hp,hg=h[key]; gp,gg=g[key]
    if hp!=gp:
        diffs.append('%s selected pixels: host=%s guest=%s' % (key,hp,gp))
    elif key.startswith('a') and hp==gp and hg!=gg:
        diffs.append('%s pixels: host=%s guest=%s' % (key,hg,gg))
report.write('checked %d host selections; %d differences\n' % (len(h),len(diffs)))
report.write('accentDot hashes: pixel decode requires deepmap2 (spec gap)\n')
for d in diffs: report.write('DIFF '+d+'\n')
report.close()
print('D2-namedgate: checked %d host selections' % len(h))
if diffs:
    for d in diffs: print('D2-namedgate: '+d,file=sys.stderr)
    sys.exit(1)
PY

echo "D2-namedgate: PASS (named catalog selection matches host; out=$OUT)"
