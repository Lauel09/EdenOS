#!/usr/bin/env python3
# E3-kextstat-check: per-check analysis of a guest serial transcript for
# tools/tests/E3-kextstat-gate.sh (extracted verbatim from the gate's inline
# heredoc by lane A8 so the arm64 and x86_64 gates share one analyzer).
# Usage: E3-kextstat-check.py EXPECT HEADER ROWS D2K
# (header/rows/d2k are extracted from the serial log by the gate shell code;
#  EXPECT is tools/tests/E3-kextstat.host.txt.  Logic and messages unchanged:
#  HOST-HEADER vs the host Mac's /usr/sbin/kextstat, GUEST-HEADER exact match,
#  Apple field widths/offsets, loaded-set and version comparison against the
#  in-guest D2 probe rows, __kernel__ skipped as Apple's kextstat does.)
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
