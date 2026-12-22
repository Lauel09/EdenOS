#!/bin/sh
# D7 stretch gate: guest clean-login zsh PATH vs the committed host output.
# This is a measurement/handoff gate: it prints the exact differing PATH
# rather than claiming parity the guest cannot yet provide (the guest ships
# no /etc/zprofile or /usr/libexec/path_helper; both are outside D7 paths).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D7-zpath
P=$ROOT/tools/tests/D7-parity
SYS=$ROOT/../build/sysroot
REF=$P/D7-zsh-path.host.txt
SERIAL=$ROOT/out/D7-zpath.serial.txt
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then echo "D7 zsh: low disk" >&2; exit 2; fi

rm -rf "$SYS/usr/local/bin/d7zdir"
mkdir -p "$SYS/usr/local/bin/d7zdir"
cp "$P/D7-zsh-path-probe.sh" "$SYS/usr/local/bin/d7-zsh-path-probe.sh"
chmod 755 "$SYS/usr/local/bin/d7-zsh-path-probe.sh"

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
sh /usr/local/bin/d7-zsh-path-probe.sh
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
printf 'D7 %s %s zsh-path\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D7 zsh: took $SLOT, booting"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$SERIAL" \
    --stop-on 'D7ZDONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D7 zsh FAIL: boot rc=$rc"; tail -10 "$OUT-run.log"; exit 1; }

python3 - "$OUT/serial.log" "$REF" "$OUT/report.txt" <<'PY'
import re, sys
log, ref, rep = sys.argv[1:4]
def parse(p):
    d = open(p, errors='replace').read().replace('\r', '')
    m = re.search(r'D7Z:path:(\d+):([^\n]*)', d)
    return (int(m.group(1)), m.group(2).rstrip()) if m else None
h = parse(ref)
g = parse(log)
lines = []
if h == g:
    lines.append('zshpath PASS  %s' % (h[1],))
else:
    lines.append('zshpath DIFF  host=%r guest=%r' % (h, g))
    lines.append('NOTE: guest has no /etc/zprofile or /usr/libexec/path_helper;')
    lines.append('      owned-path change needed in BSD/etc and BSD/usr.libexec.')
open(rep, 'w').write('\n'.join(lines) + '\n')
print('\n'.join(lines))
sys.exit(0 if h == g else 1)
PY
prc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
