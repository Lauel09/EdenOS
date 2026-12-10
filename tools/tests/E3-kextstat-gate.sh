#!/bin/bash
# E3 step 4 gate: the real Apple kextstat tool (Kernel/kext_tools/kextstat_main.c)
# prints every loaded kext in Apple's column format in the guest.
#
# Checks: host kextstat header (Apple SDK/source format, host probe on the
# Apple Silicon Mac), exact guest header, per-row Apple field widths and
# UUID/version columns, and the set of loaded bundle IDs+versions against the
# D2 KextManagerCopyLoadedKextInfo probe in the same boot.  __kernel__ is
# skipped by Apple's kextstat (kextstat_main.c loadTag 0), so the D2 probe's
# __kernel__ row is excluded from the name-set comparison with that cause.
#
# Takes one bootslot, runs the boot in the foreground, always releases it.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=${E3_COORD:-}
if [ -z "$COORD" ]; then
  for c in "$ROOT/../coord" "$RT/coord" "$ROOT/../../coord"; do
    [ -d "$c" ] && { COORD=$c; break; }
  done
  COORD=${COORD:-$ROOT/../coord}
fi
OUT=${E3_OUT:-out/E3-kextstat}
EXPECT=$ROOT/tools/tests/E3-kextstat.host.txt
SLOT_WAIT=${E3_SLOT_WAIT:-1800}
BOOT_TIMEOUT=${E3_BOOT_TIMEOUT:-900}
MARKER="E3KS-GATE-$((7*8))"

fail() { echo "E3-kextstat: FAIL $*"; exit 1; }
run_capped() {
  cap=$1; shift
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 10 "$cap" "$@"
    return $?
  fi
  python3 - "$cap" "$@" <<'PY'
import subprocess, sys
cap = int(sys.argv[1])
try:
    sys.exit(subprocess.run(sys.argv[2:], timeout=cap).returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("host command exceeded %ss\n" % cap)
    sys.exit(124)
PY
}
case $SLOT_WAIT in ''|*[!0-9]*) fail "bad E3_SLOT_WAIT=$SLOT_WAIT";; esac
cd "$ROOT" || exit 2
[ -f "$EXPECT" ] || fail "no expected file $EXPECT"
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low (${free} GB)"

run_capped 300 sh tools/tests/D2-build-kpi-kextstat.sh >/dev/null 2>&1 || \
  fail "D2 probe build (rc=$?)"
run_capped 300 sh tools/tests/E3-build-kextstat.sh >/dev/null 2>&1 || \
  fail "kextstat build (rc=$?)"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
  run_capped 120 cp -f "$RT/ravynos/tools/bootloader/BOOTX64.EFI" \
        "$ROOT/tools/bootloader/BOOTX64.EFI" || fail "no loader (rc=$?)"

SLOT=
release() {
  if [ -n "$SLOT" ]; then
    rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
    rmdir "$COORD/$SLOT" 2>/dev/null || true
    SLOT=
  fi
}
trap release EXIT HUP INT TERM
waited=0
while :; do
  for n in 1 2 3; do
    if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break; fi
  done
  [ -n "$SLOT" ] && break
  if [ "$waited" -ge "$SLOT_WAIT" ]; then
    holders=""
    for n in 1 2 3; do
      [ -f "$COORD/bootslot.$n/owner" ] && \
        holders="$holders bootslot.$n=$(tr -d '\n' < "$COORD/bootslot.$n/owner")"
    done
    fail "no bootslot within ${SLOT_WAIT}s (owners:${holders:- none})"
  fi
  sleep 20; waited=$((waited + 20))
done
printf 'E3 %s %s kextstat\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "E3-kextstat: took $SLOT after ${waited}s"

run_boot() {
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 10 "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@"
    return $?
  fi
  python3 - "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@" <<'PY'
import subprocess, sys
try:
    sys.exit(subprocess.run(sys.argv[2:], timeout=int(sys.argv[1])).returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("xnu-boot.sh exceeded %ss\n" % sys.argv[1]); sys.exit(124)
PY
}
run_boot --no-build --fast --serial-expect 'login: ' \
  --serial-input tools/tests/E3-kextstat-serial.txt \
  --stop-on "$MARKER" --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -ne 124 ] && [ "$rc" -ne 137 ] || fail "boot exceeded ${BOOT_TIMEOUT}s (see $OUT-run.log)"
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"
grep -aq 'E3KS-RC-0' "$OUT/serial.log" || fail "kextstat did not exit 0 (see $OUT/serial.log)"
grep -aq "$MARKER" "$OUT/serial.log" || fail "no gate marker (see $OUT/serial.log)"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/E3ksgate.XXXXXX") || fail "mktemp"
trap 'release; rm -rf "$tmp"' EXIT HUP INT TERM
tr -d '\r' < "$OUT/serial.log" > "$tmp/serial"
grep -a -m1 '^Index Refs ' "$tmp/serial" > "$tmp/header"
awk '/^Index Refs /{on=1; next} /^D2K /{on=0} on && /^[ ]*[0-9?]/{print}' "$tmp/serial" > "$tmp/rows"
grep -a '^D2K ' "$tmp/serial" > "$tmp/d2k"

python3 - "$EXPECT" "$tmp/header" "$tmp/rows" "$tmp/d2k" <<'PY'
import re, sys
expect_path, guest_header_path, rows_path, d2k_path = sys.argv[1:5]
lines = [l.rstrip('\n') for l in open(expect_path) if l.startswith('E3-kextstat: ')]
head = next((l.split(' ', 2)[2] for l in lines if l.startswith('E3-kextstat: HEADER ')), None)
starts = next((l.split(' ', 2)[2] for l in lines if l.startswith('E3-kextstat: COLUMN-STARTS ')), None)
if not head or not starts:
    print('E3-kextstat: EXPECT FAIL no HEADER/COLUMN-STARTS in expected file'); sys.exit(1)

# Host probe: the Apple Silicon Mac's kextstat prints the same header.
import subprocess
try:
    host = subprocess.run(['/usr/sbin/kextstat'], stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, timeout=120).stdout.decode('utf-8', 'replace')
    host_header = next((l for l in host.splitlines() if l.startswith('Index Refs ')), None)
except (OSError, subprocess.TimeoutExpired):
    host_header = None
if host_header == head:
    print('E3-kextstat: HOST-HEADER PASS (Apple /usr/sbin/kextstat)')
else:
    print('E3-kextstat: HOST-HEADER FAIL expected=%r host=%r' % (head, host_header))
    sys.exit(1)
guest_header = open(guest_header_path).read().rstrip('\n')
if guest_header == head:
    print('E3-kextstat: GUEST-HEADER PASS (matches Apple source and host)')
else:
    print('E3-kextstat: GUEST-HEADER FAIL expected=%r guest=%r' % (head, guest_header))
    sys.exit(1)

# Apple's kextstat_main.c:87-95 header and :318-418 field widths, verbatim.
# Apple printf("%#x", 0) emits "0", not "0x0" (host kextstat shows the same).
num = r'(?:0x[0-9a-fA-F]+|0|\?\?)'
pat = re.compile(r'^\s*(\d{1,5}|\?\?)\s+(\d{1,4}|\?\?)\s+'
                 r'(' + num + r')\s+(' + num + r')\s+'
                 r'(' + num + r')\s+(\S+)\s+\(([^)]*)\)\s+'
                 r'([0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}|no UUID)'
                 r'( <(?:[\d? ]*)>)?$')

def canon(v):
    parts = v.split('.')
    while len(parts) > 1 and parts[-1] == '0':
        parts.pop()
    return '.'.join(parts)

rows = [l.rstrip('\n') for l in open(rows_path) if l.strip()]
if not rows:
    print('E3-kextstat: ROWS FAIL no kextstat data rows'); sys.exit(1)
bad = 0
got = {}
for line in rows:
    m = pat.match(line)
    if not m:
        print('E3-kextstat: FORMAT FAIL %r' % line); bad += 1; continue
    # Fixed columns from the Apple format (host header offsets in the
    # committed expected-values file, not typed into the gate).
    cols = dict(tok.split('=', 1) for tok in starts.split())
    for key, a, b in (('index', '0', '5'), ('refs', '5', '10'),
                      ('address', '10', '29'), ('size', '29', '40'),
                      ('wired', '40', int(cols['name']) - 1)):
        if not line[int(a):int(b)].strip():
            print('E3-kextstat: COLUMN FAIL %s empty in %r' % (key, line)); bad += 1
    name_at = int(cols['name'])
    if line[name_at:].split(' ', 1)[0] != m.group(6):
        print('E3-kextstat: COLUMN FAIL name offset in %r' % line); bad += 1
    got[m.group(6)] = m.group(7)
if bad:
    print('E3-kextstat: FORMAT FAIL %d rows' % bad); sys.exit(1)
print('E3-kextstat: FORMAT PASS (%d rows, Apple field widths, UUID/version columns)' % len(rows))

d2k = {}
for line in open(d2k_path):
    p = line.rstrip('\n').split()
    if len(p) >= 3 and p[0] == 'D2K':
        d2k[p[1]] = p[2]
d2k.pop('__kernel__', None)  # kextstat_main.c: never prints loadTag 0
missing = sorted(set(d2k) - set(got))
extra = sorted(set(got) - set(d2k))
vbad = sorted(b for b in set(d2k) & set(got) if canon(d2k[b]) != canon(got[b]))
if missing:
    print('E3-kextstat: NAMESET FAIL missing=%s' % ','.join(missing)); bad += 1
if extra:
    print('E3-kextstat: NAMESET FAIL extra=%s' % ','.join(extra)); bad += 1
if vbad:
    for b in vbad:
        print('E3-kextstat: VERSION FAIL %s kextstat=%s probe=%s' % (b, got[b], d2k[b]))
    bad += 1
if bad:
    print('E3-kextstat: FAIL %d per-check differences' % bad); sys.exit(1)
print('E3-kextstat: NAMESET PASS (%d loaded kexts, __kernel__ skipped as Apple does)' % len(got))
print('E3-kextstat: VERSIONS PASS (kextstat vs KextManagerCopyLoadedKextInfo, canonical)')
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
[ "$rc" -eq 0 ] || { echo "E3-kextstat: FAIL per-check (out=$OUT)" >&2; exit "$rc"; }
echo "E3-kextstat: PASS (out=$OUT)"
