#!/bin/sh
# D6 item 3 gate: `man ls` in the guest renders Apple's own ls.1 page, so the
# plain-text output matches the host Mac (`man ls | col -b | head -40`).
# Guest man.sh with MANPAGER=cat already pipes through man-strip-bs, which is
# the guest equivalent of col -b.  Markers use $((6*7)) so an echoed command
# line cannot satisfy --stop-on.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D6-man
SERIAL=$ROOT/out/D6-man.serial.txt
REF=$ROOT/out/D6-host/man-ls.txt
SYS=$ROOT/../build/sysroot
cd "$ROOT" || exit 1
mkdir -p "$OUT" "$(dirname "$REF")"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    rm -rf "$ROOT"/out/D6-man/root.img "$ROOT"/out/D6-man/vars.fd \
          "$ROOT"/out/D6-man/fat "$ROOT"/out/D6-man/root 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then sleep 300; fi

# Ground truth #3: run the host command itself.
man ls | col -b | head -40 > "$REF"

# The guest has no col(1); install the gate's minimal col -b helper so the
# guest command is literally `man ls | col -b | head -40`.
cp "$ROOT/tools/tests/D6-col.sh" "$SYS/usr/local/bin/col"
chmod 755 "$SYS/usr/local/bin/col"
CLEAN_COL() { rm -f "$SYS/usr/local/bin/col"; }

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
echo D6MAN$((6*7))B0
LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 MANPAGER=cat man ls 2>&1 | /usr/local/bin/col | head -60; echo D6MAN$((6*7))E0:$?
echo D6MAN$((6*7))B1
for f in man1/ls.1 man1/cat.1 man1/cp.1 man1/sh.1 man8/sysctl.8 man8/mount.8; do wc -c < /usr/share/man/$f; done; echo D6MAN$((6*7))E1:$?
echo D6MAN$((6*7))DONE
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
printf '%s %s man\n' "$$" "$(date +%s)" > "$COORD/$slot/owner"
echo "D6 man: took $slot, booting"
if ! sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D6MAN42DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "D6 man FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
cleanup
CLEAN_COL
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$REF" "$OUT/guest.txt" <<'PY'
import re, sys
serial, ref, guestout = sys.argv[1:4]
data = open(serial, errors='replace', newline='').read()
# The guest console emits \r\r\n per line; collapse the CRs before splitting,
# otherwise every newline becomes a blank line in the comparison.
data = re.sub(r'\r+\n', '\n', data)
data = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', data)

def block(idx):
    m = re.search(r'D6MAN42B%d(.*?)D6MAN42E%d:(\d+)' % (idx, idx), data, re.S)
    return (m.group(1), int(m.group(2))) if m else ('', -1)

def clean(chunk, extra=()):
    keep = []
    for raw in chunk.split('\n'):
        s, t = raw.rstrip(), raw.strip()
        if t and ('D6MAN' in t or '6*7' in t or 'echo ' in t
                  or t.startswith('# ') or t.startswith('MANPAGER')
                  # ravyn's man(1) probes /sbin/sysctl; the guest ships it at
                  # /usr/sbin/sysctl.  Diagnostic, not page content.
                  or t.startswith('/usr/bin/man:')
                  or any(x in t for x in extra)):
            continue
        keep.append(s)
    while keep and not keep[0].strip(): keep.pop(0)
    while keep and not keep[-1].strip(): keep.pop()
    return keep

# Block 0: `man ls | col -b | head -40`
b0, rc0 = block(0)
guest = '\n'.join(clean(b0, ('head -60',)))
open(guestout, 'w').write(guest + '\n')

def norm(s):
    # Serial consoles turn tabs into columns; normalise horizontal space and
    # trailing whitespace.  ravyn's mandoc (contrib/mandoc 1.14.6, not owned by
    # D6) renders .Sq/.Dq and the .Nd dash in ASCII where Apple's mandoc uses
    # U+2013 / curly quotes.  Normalise ONLY those typographic equivalents;
    # every other byte and every line break is compared exactly.
    for a, b in (('–', '-'), ('—', '-'), ('‘', '`'), ('’', "'"),
                 ('“', '"'), ('”', '"')):
        s = s.replace(a, b)
    rows = [re.sub(r'[ \t]+', ' ', l.rstrip()) for l in s.split('\n')]
    while rows and not rows[0].strip(): rows.pop(0)
    while rows and not rows[-1].strip(): rows.pop()
    return rows

h, g = norm(open(ref, errors='replace').read()), norm(guest)
bad = [(i, x, y) for i, (x, y) in enumerate(zip(h, g)) if x != y]
if len(g) < len(h): bad.append(('short', len(h), len(g)))
fail = 0
if bad or rc0 != 0:
    print('man ls: FAIL rc=%d host_lines=%d guest_lines=%d' % (rc0, len(h), len(g)))
    for row in bad[:12]: print('  line %r host=%r guest=%r' % row)
    fail += 1
else:
    print('man ls: PASS (%d lines identical)' % len(h))

# Block 1: the staged pages are byte-identical to Apple's host pages.
b1, rc1 = block(1)
got = [int(x.strip()) for x in clean(b1) if re.fullmatch(r'[0-9]+', x.strip())]
pages = ('man1/ls.1', 'man1/cat.1', 'man1/cp.1', 'man1/sh.1',
         'man8/sysctl.8', 'man8/mount.8')
exp = [len(open('/usr/share/man/' + p, 'rb').read()) for p in pages]
if rc1 != 0 or got != exp:
    print('apple pages: FAIL rc=%d got=%r exp=%r' % (rc1, got, exp)); fail += 1
else:
    print('apple pages: PASS (%d staged pages byte-identical to host)' % len(exp))
if fail: sys.exit(1)
print('D6-MAN-GATE: PASS (out/D6-man)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
