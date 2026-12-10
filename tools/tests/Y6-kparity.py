#!/usr/bin/env python3
"""Y6 kernel-parity table: compare host probe output with guest serial output.

Usage: Y6-kparity.py <guest-serial.log> <host-all.txt>
Prints one table and exits non-zero on any failed comparison.
"""
import sys

serial, hostfile = sys.argv[1], sys.argv[2]


def add(d, nd, line):
    line = line.strip()
    if not line or '=' not in line or line.startswith('#'):
        return
    if line.startswith('name='):
        # Composite sysctl row: key it by the sysctl name, keep the whole row.
        nd[line.split()[0].split('=', 1)[1]] = line
    else:
        k, v = line.split('=', 1)
        d[k] = v.strip()


def parse_serial(path):
    d, nd = {}, {}
    for tag in ('SYSCTL', 'LIBPROC', 'LIMITS', 'TIME'):
        inside = False
        for line in open(path, errors='replace'):
            line = line.replace('\r', '')
            if 'Y6-%s-BEGIN' % tag in line:
                inside = True
                continue
            if 'Y6-%s-END' % tag in line:
                inside = False
                continue
            if inside:
                add(d, nd, line)
    return d, nd


host, host_names = {}, {}
for line in open(hostfile, errors='replace'):
    add(host, host_names, line)
guest, guest_names = parse_serial(serial)

rows = []   # (group, key, host, guest, result)
info = []
fails = []


def field(s, key):
    for tok in s.split():
        if tok.startswith(key + '='):
            return tok.split('=', 1)[1]
    return '?'


# --- sysctl: existence + type must match; sizes/values may differ by machine.
arch_exempt = {'machdep.cpu.features'}  # host arm64 lacks it; Apple xnu x86 defines it (A)
for n in sorted(host_names):
    h, g = host_names.get(n), guest_names.get(n)
    if g is None:
        fails.append('sysctl/%s: guest line missing' % n)
        continue
    he, ge = field(h, 'exist'), field(g, 'exist')
    ht, gt = field(h, 'type'), field(g, 'type')
    if n in arch_exempt:
        info.append('%s: host=%s/%s guest=%s/%s (arch: Apple xnu x86 has it)' %
                    (n, he, ht, ge, gt))
        rows.append(('sysctl', n, ht, gt, 'INFO'))
    elif he != ge or ht != gt:
        fails.append('sysctl/%s: host=%s/%s guest=%s/%s' % (n, he, ht, ge, gt))
        rows.append(('sysctl', n, ht + '/' + he, gt + '/' + ge, 'FAIL'))
    else:
        rows.append(('sysctl', n, ht, gt, 'PASS'))
    hs, gs = field(h, 'sizeclass'), field(g, 'sizeclass')
    if hs != gs:
        info.append('%s sizeclass: host=%s guest=%s (value length)' % (n, hs, gs))

# --- libproc: every field must match byte-for-byte.
for k in sorted(k for k in host if k.startswith((
        'sizeof_', 'PROC_', 'pidinfo_', 'pbi_', 'ptinfo_', 'name_', 'path_', 'listpids_'))):
    if guest.get(k) != host[k]:
        fails.append('libproc/%s: host=%s guest=%s' % (k, host[k], guest.get(k)))
        rows.append(('libproc', k, host[k], str(guest.get(k)), 'FAIL'))
    else:
        rows.append(('libproc', k, host[k], guest[k], 'PASS'))

# --- limits: compare only Apple-fixed defaults; record machine-dependent ones.
compare_limits = set('''
soft_CORE hard_CORE soft_CPU hard_CPU soft_DATA hard_DATA soft_FSIZE hard_FSIZE
soft_AS hard_AS soft_RSS hard_RSS soft_MEMLOCK hard_MEMLOCK hard_NOFILE
thread_default_stack thread_create_ok thread_join_ok
sc_CLK_TCK sc_JOB_CONTROL sc_SAVED_IDS
'''.split())
info_limits = set('''
soft_NOFILE soft_STACK hard_STACK soft_NPROC hard_NPROC
sc_ARG_MAX sc_CHILD_MAX sc_OPEN_MAX sc_NPROC_CONF sc_NPROC_ONLN
sc_PAGESIZE sc_PHYS_PAGES
'''.split())
for k in sorted(k for k in host if k.startswith(('soft_', 'hard_', 'sc_', 'thread_'))):
    h, g = host[k], guest.get(k)
    if k in compare_limits:
        if g != h:
            fails.append('limits/%s: host=%s guest=%s' % (k, h, g))
            rows.append(('limits', k, h, str(g), 'FAIL'))
        else:
            rows.append(('limits', k, h, g, 'PASS'))
    elif k in info_limits:
        info.append('%s: host=%s guest=%s (RAM/CPU/arch/launchd)' % (k, h, g))
        rows.append(('limits', k, h, str(g), 'INFO'))

# --- time: agreement + clock availability must hold; timebase is arch-specific.
for k in ('clock_monotonic_ok', 'agree'):
    h, g = host.get(k), guest.get(k)
    if g != h or g != '1':
        fails.append('time/%s: host=%s guest=%s' % (k, h, g))
        rows.append(('time', k, str(h), str(g), 'FAIL'))
    else:
        rows.append(('time', k, h, g, 'PASS'))
info.append('timebase: host=%s/%s guest=%s/%s (arm64 125/3; Apple x86_64 1/1)' %
            (host.get('timebase_num'), host.get('timebase_den'),
             guest.get('timebase_num'), guest.get('timebase_den')))

# --- print one table.
print('Y6-KPARITY TABLE')
print('%-9s %-28s %-14s %-14s %s' % ('probe', 'key', 'host', 'guest', 'result'))
for grp, k, h, g, r in rows:
    print('%-9s %-28s %-14s %-14s %s' % (grp, k[:28], h[:14], g[:14], r))
print('Y6-KPARITY INFO (recorded, not compared):')
for i in info:
    print('  ' + i)
np = sum(1 for r in rows if r[4] == 'PASS')
nf = sum(1 for r in rows if r[4] == 'FAIL')
if fails:
    print('Y6-kparity FAIL: %d/%d PASS, %d FAIL' % (np, np + nf, nf))
    for f in fails:
        print('  ' + f)
    sys.exit(1)
print('Y6-kparity PASS: %d/%d compared rows match; %d INFO differences' %
      (np, np + nf, len(info)))
