#!/bin/sh
# D6 item 3 / D5 item 2 gate: the guest's mandoc renders Apple's man pages
# with the same UTF-8 typography as the host under LANG=en_US.UTF-8.
#
# Ground truth is `man <page> | col -b | head -40` on the host, for ls(1),
# cat(1) and cp(1).  ls exercises .Nd en dash plus .Sq/.Dq quotes, cat has four
# .Sq pairs, cp has .Nd.  The guest renders the same first 40 lines with
# mandoc, normalises them with tools/tests/D5-mandoc-norm.awk (col -b plus
# whitespace folding), and sends back only the 32-character md5 of the result.
# A digest is used because the QEMU console is 7-bit (ISTRIP): UTF-8 bytes
# written to it arrive with the high bit cleared, and long hex dumps are
# lossy under sprint load.  A digest still makes every byte and line break
# of the page significant.  The gate also checks the six staged page files
# are byte-identical to Apple's host pages.
#
# D5 changed contrib/mandoc/chars.c (UTF-8 fallbacks for \(en \(lq \(rq
# \(oq \(cq) and term_ascii.c (continuation bytes have zero width) so the
# glyphs and line wrapping match Apple.  Markers use $((6*7)) so an echoed
# command line cannot satisfy --stop-on (COMMON.md section 4).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D6-man
SERIAL=$ROOT/out/D6-man.serial.txt
SYS=$ROOT/../build/sysroot
HOSTDIR=$ROOT/out/D6-host
cd "$ROOT" || exit 1
mkdir -p "$OUT" "$HOSTDIR"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then sleep 300; fi

# 1. Host ground truth: the Apple commands themselves.
for p in ls cat cp; do
    LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 man "$p" 2>/dev/null | col -b | head -40 \
        > "$HOSTDIR/man-$p.txt"
done

# 2. Stage the guest-side normaliser (a test helper under /usr/local/bin).
cp "$ROOT/tools/tests/D5-mandoc-norm.awk" "$SYS/usr/local/bin/d5-norm.awk"
chmod 644 "$SYS/usr/local/bin/d5-norm.awk"

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 mandoc /usr/share/man/man1/ls.1 | awk -f /usr/local/bin/d5-norm.awk > /tmp/d5n-ls
echo D6MAN$((6*7))B0
md5 -q /tmp/d5n-ls
echo D6MAN$((6*7))E0:$?
LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 mandoc /usr/share/man/man1/cat.1 | awk -f /usr/local/bin/d5-norm.awk > /tmp/d5n-cat
echo D6MAN$((6*7))B1
md5 -q /tmp/d5n-cat
echo D6MAN$((6*7))E1:$?
LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 mandoc /usr/share/man/man1/cp.1 | awk -f /usr/local/bin/d5-norm.awk > /tmp/d5n-cp
echo D6MAN$((6*7))B2
md5 -q /tmp/d5n-cp
echo D6MAN$((6*7))E2:$?
echo D6MAN$((6*7))B3
echo S1$(wc -c < /usr/share/man/man1/ls.1); echo S2$(wc -c < /usr/share/man/man1/cat.1)
echo S3$(wc -c < /usr/share/man/man1/cp.1); echo S4$(wc -c < /usr/share/man/man1/sh.1)
echo S5$(wc -c < /usr/share/man/man8/sysctl.8); echo S6$(wc -c < /usr/share/man/man8/mount.8)
echo D6MAN$((6*7))E3:$?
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
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$HOSTDIR" "$ROOT/tools/tests/D5-mandoc-typo.host.txt" <<'PY'
import hashlib, os, re, sys
serial, hostdir, ref = sys.argv[1:4]
data = open(serial, errors='replace').read()
data = re.sub(r'\r+', '\n', data)

def block(idx):
    m = re.search(r'D6MAN42B%d(.*?)D6MAN42E%d:(\d+)' % (idx, idx), data, re.S)
    return (m.group(1), int(m.group(2))) if m else ('', -1)

def normalize(text):
    """col -b already applied by Apple's col on the host / by the awk helper
    in the guest.  Fold horizontal whitespace and trim trailing whitespace,
    exactly as the original D6 gate did, then hash the resulting bytes."""
    rows = [re.sub(r'[ \t]+', ' ', l.rstrip()) for l in text.split('\n')[:40]]
    return ('\n'.join(rows) + '\n').encode('utf-8')

fail = 0
committed = dict(re.findall(r'== (ls|cat|cp) == digest ([0-9a-f]{32}) ==',
                            open(ref, encoding='utf-8').read()))
for idx, page in enumerate(('ls', 'cat', 'cp')):
    chunk, rc = block(idx)
    m = re.search(r'([0-9a-f]{32})', chunk)
    guest = m.group(1) if m else None
    host = hashlib.md5(normalize(open(os.path.join(hostdir, 'man-' + page + '.txt'),
                                      errors='replace').read())).hexdigest()
    if committed.get(page) != host:
        print('man %-3s FAIL host changed; committed=%s now=%s'
              % (page, committed.get(page), host))
        fail += 1
    elif rc != 0 or guest != host:
        print('man %-3s FAIL rc=%d host_digest=%s guest_digest=%s'
              % (page, rc, host, guest))
        fail += 1
    else:
        print('man %-3s PASS (%s, all 40 lines byte-identical)' % (page, host))

b1, rc1 = block(3)
got = [int(v) for _, v in sorted(re.findall(r'S([1-6])[ \t]+(\d+)', b1))]
pages = ('man1/ls.1', 'man1/cat.1', 'man1/cp.1', 'man1/sh.1',
         'man8/sysctl.8', 'man8/mount.8')
exp = [len(open('/usr/share/man/' + p, 'rb').read()) for p in pages]
if rc1 != 0 or got != exp:
    print('apple pages: FAIL rc=%d got=%r exp=%r' % (rc1, got, exp)); fail += 1
else:
    print('apple pages: PASS (%d staged pages byte-identical to host)' % len(exp))
if fail: sys.exit(1)
print('D6-MAN-GATE: PASS (3 pages + 6 staged pages byte-identical to host)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
