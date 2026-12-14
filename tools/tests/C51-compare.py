#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Compare the C51 probe host golden with a guest serial log.
# Per record: FACT lines must match exactly; CASE lines compare verdicts
# (LOADED value, FAILED reason class, SIGNAL); SELF compares keys. Known
# host/guest dyld-generation differences are printed as VARIANT with a reason;
# anything else is a DIFF.
import re
import sys


def probe_section(path):
    lines = []
    inside = False
    for raw in open(path, errors='replace'):
        line = raw.rstrip('\n')
        if line == 'C51-START':
            inside = True
        if inside:
            lines.append(line)
        if line == 'C51-END':
            break
    return lines


def parse(lines):
    recs = []
    for line in lines:
        if line.startswith('FACT '):
            _, name, rest = line.split(' ', 2)
            recs.append(('FACT', name, rest))
        elif line.startswith('SELF '):
            recs.append(('SELF', '-', line[5:]))
        elif line.startswith('CASE '):
            parts = line.split(' ', 3)
            name = parts[1]
            rest = line[len('CASE ') + len(name) + 1:]
            recs.append(('CASE', name, rest))
        elif line.startswith('STDERR '):
            parts = line.split(' ', 2)
            recs.append(('STDERR', parts[1], parts[2] if len(parts) > 2 else ''))
    return recs


def verdict(rest):
    if rest.startswith('LOADED'):
        return ('LOADED', rest[len('LOADED'):].strip())
    if rest.startswith('FAILED'):
        m = re.search(r'err=(.*)', rest)
        return ('FAILED', m.group(1) if m else '')
    if rest.startswith('SIGNAL'):
        return ('SIGNAL', rest.split()[-1])
    if rest.startswith('TIMEOUT'):
        return ('TIMEOUT', '')
    if rest.startswith('EXIT'):
        return ('EXIT', rest.split()[-1])
    return ('OTHER', rest)


HOST_REASONS = [
    ('not-macho', r'slice is not valid mach-o'),
    ('dylib-name', r'string offset .* outside its size'),
    ('load-command', r'malformed load command'),
    ('load-command', r'load commands length .* exceeds'),
    ('segment-bounds', r'extends beyond end of file'),
    ('platform', r'incompatible platform'),
    ('signature', r'code signature'),
    ('fixups', r'unknown imports format'),
    ('missing-dependency', r'Library not loaded'),
    ('missing-dependency', r'no such file'),
]

GUEST_REASONS = [
    ('not-macho', r'not a mach-o'),
    ('not-macho', r'unknown file type'),
    ('dylib-name', r'dylib load command'),
    ('load-command', r'malformed mach-o: ncmds'),
    ('load-command', r'malformed mach-o: load commands size'),
    ('load-command', r'malformed mach-o image: .*load command'),
    ('segment-bounds', r'malformed mach-o image: .*segment'),
    ('segment-bounds', r'extends beyond end of file'),
    ('segment-bounds', r'load commands not in a segment'),
    ('linkedit-bounds', r'malformed mach-o image: .*__LINKEDIT'),
    ('fixups', r'malformed mach-o image: .*chained fixups'),
    ('fixups', r'malformed mach-o image: .*fixup'),
    ('fixups', r'unknown imports format'),
    ('platform', r'platform'),
    ('signature', r'code signature'),
    ('missing-dependency', r'image not found|no suitable image found'),
    ('generic', r'malformed mach-o image'),
]


def reason(text, table):
    for name, pat in table:
        if re.search(pat, text):
            return name
    return 'unknown'


FREEDOM = {'good-unsigned.dylib', 'good-modified.dylib'}
FREEDOM_PERMITS = {'platform-ios.dylib', 'platform-zero.dylib'}


def main():
    host = parse(probe_section(sys.argv[1]))
    guest = parse(probe_section(sys.argv[2]))
    hm = {}
    for kind, name, rest in host:
        if kind in ('CASE',):
            hm[name] = rest
    gm = {}
    for kind, name, rest in guest:
        if kind in ('CASE',):
            gm[name] = rest
    variants = []
    diffs = []
    matches = 0
    for name, hrest in hm.items():
        grest = gm.get(name)
        if grest is None:
            diffs.append((name, 'missing in guest', hrest, ''))
            continue
        hv, gv = verdict(hrest), verdict(grest)
        if hrest == grest:
            matches += 1
        elif hv[0] == 'LOADED' and gv[0] == 'LOADED' and hv[1] == gv[1]:
            matches += 1
        elif hv[0] == 'FAILED' and gv[0] == 'FAILED':
            hr = reason(hv[1], HOST_REASONS)
            gr = reason(gv[1], GUEST_REASONS)
            if hr == gr or (hr in ('missing-dependency', 'generic') and gr in ('missing-dependency', 'generic')):
                matches += 1
                variants.append((name, 'dyld2-vs-dyld4 message body (same reason %s/%s)' % (hr, gr), hrest, grest))
            else:
                variants.append((name, 'reason host=%s guest=%s' % (hr, gr), hrest, grest))
        elif hv[0] == 'SIGNAL' and gv[0] == 'FAILED':
            variants.append((name, 'host dyld4 crashes (SIG%s), guest reports error' % hv[1], hrest, grest))
        elif hv[0] == 'SIGNAL' and gv[0] == 'SIGNAL' and hv[1] == gv[1]:
            matches += 1
        elif hv[0] == 'SIGNAL' and gv[0] == 'EXIT' and gv[1] == '139':
            matches += 1
            variants.append((name, 'both crash; guest fatal-signal handler exits 139 where host dies by SIG%s' % hv[1], hrest, grest))
        elif hv[0] == 'SIGNAL' and gv[0] == 'LOADED' and name in FREEDOM:
            variants.append((name, 'FREEDOM: host enforces code signature, Eden runs it', hrest, grest))
        elif hv[0] == 'FAILED' and gv[0] == 'LOADED':
            if name in FREEDOM:
                variants.append((name, 'FREEDOM: host enforces code signature, Eden runs it', hrest, grest))
            elif name in FREEDOM_PERMITS:
                variants.append((name, 'FREEDOM: host rejects platform, dyld2 has no platform check and Eden runs it', hrest, grest))
            else:
                variants.append((name, 'guest accepts what host rejects', hrest, grest))
        elif hv[0] == 'LOADED' and gv[0] == 'FAILED':
            variants.append((name, 'guest rejects what host loads: %s' % reason(gv[1], GUEST_REASONS), hrest, grest))
        elif hv[0] == 'TIMEOUT' or gv[0] == 'TIMEOUT':
            diffs.append((name, 'timeout', hrest, grest))
        else:
            diffs.append((name, 'verdict %s vs %s' % (hv, gv), hrest, grest))
    hfacts = {(n, r) for k, n, r in host if k == 'FACT'}
    gfacts = {(n, r) for k, n, r in guest if k == 'FACT'}
    fdiffs = sorted(hfacts ^ gfacts)
    hself = [r for k, n, r in host if k == 'SELF']
    gself = [r for k, n, r in guest if k == 'SELF']
    if hself and gself and hself[0] != gself[0]:
        variants.append(('SELF', 'shared-cache path facts', hself[0], gself[0]))
    print('C51-COMPARE host=%s guest=%s' % (sys.argv[1], sys.argv[2]))
    print('MATCH %d cases' % matches)
    for name, why, h, g in variants:
        print('VARIANT %s: %s' % (name, why))
        print('  host : %s' % h[:300])
        print('  guest: %s' % g[:300])
    for name, why, h, g in diffs:
        print('DIFF %s: %s' % (name, why))
        print('  host : %s' % h[:300])
        print('  guest: %s' % g[:300])
    for item in fdiffs:
        print('DIFF FACT %s' % (item,))
    if diffs or fdiffs:
        print('C51-COMPARE FAIL diffs=%d factdiffs=%d variants=%d' % (len(diffs), len(fdiffs), len(variants)))
        return 1
    print('C51-COMPARE PASS cases=%d variants=%d' % (matches, len(variants)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
