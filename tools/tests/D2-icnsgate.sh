#!/bin/sh
# D2 gate, step 4: -[NSImage initWithContentsOfFile:] on an unmodified host
# .icns app icon must produce the host's bitmaps for at least three sizes.
# Usage: sh tools/tests/D2-icnsgate.sh [out/D2-icns-N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D2-icns-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
HOST=$ROOT/tools/tests/D2-icns.host.txt
mkdir -p "$OUT" "$TMP/D2"
fail() { echo "D2-icnsgate: FAIL: $*" >&2; exit 1; }

sh "$ROOT/tools/tests/D2-build-carappkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-icnsprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest probe build"; }
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

cat > "$TMP/D2/icns-serial.txt" <<'EOF'
echo D2ICNS-BEGIN
/sbin/mount_hfs -o update /dev/disk1s1 /
/usr/local/bin/D2-icnsprobe /usr/local/bin/D2data/AppIcon.icns; echo D2ICNS-RC=$?
echo D2ICNS-FINAL-$((6*17))
EOF

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$TMP/D2/icns-serial.txt" \
    --stop-on "D2ICNS-FINAL-$((6*17))" --secs "${D2_SECS:-900}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D2ICNS-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D2ICNS-RC=0' "$log" || fail "guest probe exited nonzero"

python3 - "$HOST" "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys
def facts(path):
    out={}
    for line in open(path,errors='replace'):
        i=line.find('D2I REP ')
        if i<0: continue
        p=line[i:].split()
        if len(p)>=4: out[p[2]]=p[3]
    return out
h=facts(sys.argv[1]); g=facts(sys.argv[2])
report=open(sys.argv[3],'w')
diffs=[]
for size in sorted(h):
    if size not in g: diffs.append('%s: missing in guest' % size)
    elif h[size]!=g[size]: diffs.append('%s host=%s guest=%s' % (size,h[size],g[size]))
report.write('checked %d host representations; %d differences\n' % (len(h),len(diffs)))
for d in diffs: report.write('DIFF '+d+'\n')
report.close()
print('D2-icnsgate: checked %d host sizes' % len(h))
if diffs:
    for d in diffs: print('D2-icnsgate: '+d,file=sys.stderr)
    sys.exit(1)
PY

echo "D2-icnsgate: PASS (all app icon sizes match host; out=$OUT)"
