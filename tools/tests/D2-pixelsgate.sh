#!/bin/sh
# D2 gate, step 2: decoded RGBA of five catalog renditions must be
# byte-identical to the host's NSImage -> NSBitmapImageRep output (compared
# as FNV-1a hashes plus first/last pixels, per check).
#
# Usage: sh tools/tests/D2-pixelsgate.sh [out/D2-pixels-N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D2-pixels-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
HOST=$ROOT/tools/tests/D2-pixels.host.txt
mkdir -p "$OUT" "$TMP/D2"
fail() { echo "D2-pixelsgate: FAIL: $*" >&2; exit 1; }

sh "$ROOT/tools/tests/D2-build-carappkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-carprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest probe build"; }
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

cat > "$TMP/D2/pixels-serial.txt" <<'EOF'
echo D2PIX-BEGIN
/sbin/mount_hfs -o update /dev/disk1s1 /
/usr/local/bin/D2-carprobe pxwidth /usr/local/bin/D2data/automator.car 32 64 256 512 1024; echo D2PIX-RC=$?
echo D2PIX-DONE-$((6*11))
EOF

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$TMP/D2/pixels-serial.txt" \
    --stop-on "D2PIX-DONE-$((6*11))" --secs "${D2_SECS:-900}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D2PIX-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D2PIX-RC=0' "$log" || fail "guest probe exited nonzero"

python3 - "$HOST" "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys, re
def facts(path):
    out={}
    for line in open(path, errors='replace'):
        i=line.find('D2P ')
        if i<0: continue
        p=line[i:].split()
        if len(p)>=2: out[p[1]]=' '.join(p[2:])
    return out
h=facts(sys.argv[1]); g=facts(sys.argv[2])
report=open(sys.argv[3],'w')
diffs=[]
for w in sorted(h):
    if w not in g: diffs.append('%s: missing in guest' % w)
    elif h[w]!=g[w]: diffs.append('%s host=%s guest=%s' % (w,h[w],g[w]))
report.write('checked %d renditions; %d differences\n' % (len(h),len(diffs)))
for d in diffs: report.write('DIFF '+d+'\n')
report.close()
print('D2-pixelsgate: checked %d host renditions' % len(h))
if diffs:
    for d in diffs: print('D2-pixelsgate: '+d,file=sys.stderr)
    sys.exit(1)
PY

echo "D2-pixelsgate: PASS (all five RGBA decodes match host; out=$OUT)"
