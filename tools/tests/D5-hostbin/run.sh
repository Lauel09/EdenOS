#!/bin/sh
# D5-hostbin/run.sh -- D5 milestone gate.
#
#   tools/tests/D5-hostbin/run.sh [n]
#
# Builds every probe in manifest.txt on the host with Apple's SDK, stages the
# binaries unchanged into the guest, boots once, and diffs the guest output
# against the committed host output PER PROBE (per check, never by totals).
# Strict verdict: PASS only when every probe matches and the AppKit window is
# visible in the framebuffer.  ../D5-milestone-gate.sh reports the lane's
# >=25-binary threshold while printing every FAIL from this gate verbatim.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/D5-hostbin-$N
WORK=out/D5-hostbin-work-$N
cd "$ROOT" || exit 2
mkdir -p "$WORK"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D5-gate: disk low ($free GB)" >&2; exit 2; }

echo "D5-gate: build host binaries (Apple SDK, never ravyn SDK)"
[ -x "$HERE/bin/d5_files" ] || sh "$HERE/build.sh" || exit 2
sh "$HERE/stage.sh" || exit 2

# One boot drives every probe.  sleep(8) lets the AppKit app finish before the
# end marker.  The marker is arithmetic so the echoed command cannot match it.
{
    echo 'mount -uw /'
    while read -r name src def link; do
        case "$name" in ''|\#*|d5_appkit) continue ;; esac
        echo "/usr/local/bin/$name"
    done < "$HERE/manifest.txt"
    # Stretch: the unmodified host /usr/bin tools from usrbin.txt.  Prefix each result
    # with a D5P: tag so the same per-probe diff covers them.
    echo 'echo abc > /private/tmp/d5-usrfile'
    echo 'echo "D5P:usr_basename:$(/usr/local/bin/basename /a/b.txt)"'
    echo 'echo "D5P:usr_dirname:$(/usr/local/bin/dirname /a/b.txt)"'
    echo '/usr/local/bin/printf "D5P:usr_printf:%04d\n" 7'
    echo 'echo "D5P:usr_head:$(/usr/local/bin/head -c 2 /private/tmp/d5-usrfile)"'
    echo 'echo "D5P:usr_tr:$(echo d5lower | /usr/local/bin/tr a-z A-Z)"'
    echo 'echo "D5P:usr_cut:$(echo a,b | /usr/local/bin/cut -d, -f2)"'
    echo 'echo "D5P:usr_sed:$(echo abc | /usr/local/bin/sed s/b/B/)"'
    echo 'echo "D5P:usr_rev:$(echo abc | /usr/local/bin/rev)"'
    echo '/usr/local/bin/true; echo "D5P:usr_true:$?"'
    echo '/usr/local/bin/false; echo "D5P:usr_false:$?"'
    echo 'echo "D5P:usr_sort:$( (echo b; echo a) | /usr/local/bin/sort | /usr/local/bin/paste -sd, -)"'
    echo 'echo "D5P:usr_uniq:$( (echo a; echo a) | /usr/local/bin/uniq | /usr/local/bin/paste -sd, -)"'
    echo 'echo "D5P:usr_fold:$(echo abcdef | /usr/local/bin/fold -w 2 | /usr/local/bin/paste -sd, -)"'
    echo 'echo "D5P:usr_paste:$( (echo a; echo b) | /usr/local/bin/paste -sd, -)"'
    # The serial console echoes each following command as the previous command's
    # output arrives; without a settle delay awk's line was spliced into the
    # echoed getconf command and the ^D5P: capture dropped it.  sleep brackets
    # the awk probe so its output lands on a line of its own (observed in
    # out/D5-hostbin-11/serial.log:582-583, fixed in -12).
    cat <<'EXTRA'
echo "D5P:usr_seq:$(/usr/local/bin/seq 1 3 | /usr/local/bin/paste -sd, -)"
echo "D5P:usr_jot:$(/usr/local/bin/jot - 1 3 | /usr/local/bin/paste -sd, -)"
echo "D5P:usr_tee:$(echo hi | /usr/local/bin/tee /private/tmp/d5-tee)"
sleep 2
echo "D5P:usr_awk:$(echo a b | /usr/local/bin/awk '{print $2}')"
sleep 2
echo "D5P:usr_getconf:$(/usr/local/bin/getconf LONG_BIT)"
echo "D5P:usr_cksum:$(/usr/local/bin/cksum /private/tmp/d5-usrfile)"
echo "D5P:usr_od:$(printf A | /usr/local/bin/od -An -tx1)"
printf 'a\nb\n' > /private/tmp/d5-ab
echo "D5P:usr_nl:$(/usr/local/bin/nl /private/tmp/d5-ab | /usr/local/bin/paste -sd, -)"
echo "D5P:usr_expand:$(printf '\tX\n' | /usr/local/bin/expand)"
printf 'a\n' > /private/tmp/d5-da
printf 'b\n' > /private/tmp/d5-db
echo "D5P:usr_diff:$(/usr/local/bin/diff /private/tmp/d5-da /private/tmp/d5-db | /usr/local/bin/paste -sd' ' -)"
EXTRA
    # AppKit needs WindowServer; the app itself logs "Failed to locate
    # service" without it (same start sequence as Y9-app-serial.txt).
    echo '/sbin/mount_hfs -o update /dev/disk1s1 /'
    echo '/bin/launchctl load /System/Library/LaunchDaemons/org.ravyn.d16ws.plist'
    echo '/bin/sleep 15'
    echo '/usr/local/bin/d5_appkit'
    echo 'sleep 8'
    echo 'echo "D5ALL-$((6*7))-DONE"'
} > "$WORK/serial.txt"
echo "D5-gate: $(grep -c '/usr/local/bin/' "$WORK/serial.txt") CLI probes + 1 AppKit app in one boot"

SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while :; do
    for s in 1 2 3; do
        if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT="bootslot.$s"; break 2; fi
    done
    echo "D5-gate: waiting for a boot slot $(date +%H:%M:%S)"; sleep 20
done
echo "D5 $(date +%s)" > "$COORD/$SLOT/owner"
echo "D5-gate: boot in $SLOT -> $OUT"

reached=0
for attempt in 1 2; do
    sh tools/xnu-boot.sh --boot-args -s --fast \
        --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
        --serial-input "$WORK/serial.txt" --stop-on 'D5ALL-42-DONE' \
        --secs 900 --out "$OUT" \
        --screendump "$OUT/app.ppm@D5P:appkit:quit" \
        > "$OUT-run.log" 2>&1
    echo "D5-gate: boot attempt $attempt rc=$?"
    if tr -d '\r' < "$OUT/serial.log" 2>/dev/null | grep -q 'D5ALL-42-DONE'; then
        reached=1; break
    fi
    echo "D5-gate: end marker absent; retrying once"
done
cleanup; SLOT=""

if [ "$reached" -ne 1 ]; then
    echo "D5-gate: FAIL boot never reached D5ALL-42-DONE"
    echo "  specific reason from host.log: $(grep -iE 'fatal|error|fail|missing|unresolved' "$OUT/host.log" 2>/dev/null | tail -3 | tr '\n' ' ')"
    echo "  specific reason from serial.log: $(tr -d '\r' < "$OUT/serial.log" 2>/dev/null | grep -iE 'dyld:|library not loaded|symbol not found|panic|crash|missing' | tail -5 | tr '\n' ' ')"
    exit 1
fi

tr -d '\r' < "$OUT/serial.log" | grep -a '^D5P:' > "$WORK/guest.txt" || true
echo "D5-gate: captured $(wc -l < "$WORK/guest.txt" | tr -d ' ') D5P: lines in guest"

python3 - "$HERE" "$WORK" "$OUT" <<'PY' || exit 1
import os, subprocess, sys
here, work, out = sys.argv[1:]
names = []
for line in open(os.path.join(here, 'manifest.txt')):
    p = line.split()
    if p and not p[0].startswith('#'):
        names.append(p[0])
guest = {}
for line in open(os.path.join(work, 'guest.txt'), errors='replace'):
    line = line.rstrip('\n')
    if ':' not in line:
        continue
    tag = line.split(':', 2)[1]
    guest.setdefault(tag, []).append(line)

def probe_tag(name):
    return name[3:] if name.startswith('d5_') else name
serial = open(os.path.join(out, 'serial.log'), errors='replace').read() \
    if os.path.exists(os.path.join(out, 'serial.log')) else ''
bad = []
for name in names:
    hostp = os.path.join(here, 'host', name + '.txt')
    want = [l.rstrip('\n') for l in open(hostp, errors='replace')]
    got = guest.get(probe_tag(name), [])
    if want == got:
        print('PASS %-16s %d/%d lines' % (name, len(got), len(want)))
        continue
    reasons = []
    for i in range(max(len(want), len(got))):
        a = want[i] if i < len(want) else '(missing)'
        b = got[i] if i < len(got) else '(missing)'
        if a != b:
            reasons.append('line %d host=%r guest=%r' % (i, a, b))
    diag = [l.strip() for l in serial.splitlines()
            if any(k in l.lower() for k in ('dyld:', 'library not loaded',
                   'symbol not found', 'unrecognized selector', 'signal',
                   'abort', 'crash', 'exception'))]
    extra = (' | diag: ' + ' ; '.join(diag[-3:])) if diag else ''
    print('FAIL %-16s %s%s' % (name, reasons[0] if reasons else 'no output', extra))
    bad.append(name)

# Stretch: five unmodified /usr/bin host tools, checked line by line.
for line in open(os.path.join(here, 'host', 'usrbin.host.txt'), errors='replace'):
    want = line.rstrip('\n')
    if not want:
        continue
    tag = want.split(':', 2)[1]
    got = guest.get(tag, [])
    if want in got:
        print('PASS %-16s host /usr/bin binary, output identical' % tag)
    else:
        print('FAIL %-16s host=%r guest=%r' % (tag, want, got))
        bad.append(tag)

ppm = os.path.join(out, 'app.ppm')
if not os.path.exists(ppm):
    print('FAIL d5_appkit     no framebuffer screendump')
    if 'd5_appkit' not in bad:
        bad.append('d5_appkit')
else:
    chk = subprocess.run(['python3', os.path.join(here, '..', '..', 'fbcheck.py'),
                          ppm, '--expect', '500,340,120,120=00ff00:0.8'],
                         capture_output=True, text=True)
    if chk.returncode != 0:
        print('FAIL d5_appkit     window pixels: ' + (chk.stdout or chk.stderr).strip()[:200])
        if 'd5_appkit' not in bad:
            bad.append('d5_appkit')
    else:
        print('PASS d5_appkit     green NSWindow visible in framebuffer')

print('D5-gate: %d/%d probes PASS' % (len(names) - len(bad), len(names)))
if bad:
    print('D5-gate: FAIL failing probes: ' + ', '.join(bad))
    sys.exit(1)
print('D5-gate: PASS all %d unmodified host-built binaries match the host' % len(names))
PY
exit $?
