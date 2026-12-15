#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
TARGET = os.path.join(ROOT, 'Libraries/Libsystem/libsystem_c/locale/FreeBSD/utf8locale.c')
UNICODE_DATA = 'Libraries/ICU/source/data/unidata/UnicodeData.txt'
EAST_ASIAN_WIDTH = 'Developer/Default.xctoolchain/llvm/libcxx/utils/data/unicode/EastAsianWidth.txt'

A, C, D, G, L, P, S, U, X, B, R = (1 << n for n in (8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18))
SW0, SW1, SW2 = 0x20000000, 0x40000000, 0x80000000
MAX = 0x110000


def repo_file(path):
    try:
        with open(os.path.join(ROOT, path), 'rb') as f:
            return f.read().decode('utf-8', 'replace')
    except FileNotFoundError:
        return subprocess.check_output(['git', '-C', ROOT, 'show', 'HEAD:' + path]).decode()


def load_categories():
    cat = ['Cn'] * MAX
    up = {}
    lo = {}
    first = None
    for ln in repo_file(UNICODE_DATA).splitlines():
        f = ln.split(';')
        if len(f) < 3:
            continue
        cp = int(f[0], 16)
        c = f[2] or 'Cn'
        if f[1].endswith(', First>'):
            first = cp
        elif f[1].endswith(', Last>'):
            for x in range(first, cp + 1):
                cat[x] = c
        else:
            cat[cp] = c
            if len(f) > 12 and f[12]:
                up[cp] = int(f[12], 16)
            if len(f) > 13 and f[13]:
                lo[cp] = int(f[13], 16)
    return cat, up, lo


def load_widths():
    eaw = {}
    for ln in repo_file(EAST_ASIAN_WIDTH).splitlines():
        ln = ln.split('#')[0].strip()
        if not ln:
            continue
        rng, w = ln.split(';')
        w = w.strip()
        if '..' in rng:
            a, b = (int(x, 16) for x in rng.split('..'))
        else:
            a = b = int(rng, 16)
        for x in range(a, b + 1):
            eaw[x] = w
    return eaw


# Case mappings postdate the host kernel's Unicode version; the host
# (towupper/towlower dump, tools/tests/C112-cprobe host facts in
# Docs/compat/C112.md) has no mapping for these codepoints.
CASE_EXCLUDE = [(0x19B, 0x19B), (0x264, 0x264), (0x1C89, 0x1C8A),
                (0xA7CB, 0xA7CF), (0xA7D2, 0xA7D5), (0xA7DA, 0xA7DC),
                (0x10D50, 0x10D65), (0x10D70, 0x10D85),
                (0x16EA0, 0x16EB8), (0x16EBB, 0x16ED3)]
# Host-probe adjustments to vendored UnicodeData simple mappings:
# digraph titlecase letters do not lowercase on the host, and the
# Greek tonos capitals pair differently in the host's Unicode version.
CASE_LOWER_ADJUST = {0x1C5: 0x1C5, 0x1C8: 0x1C8, 0x1CB: 0x1CB,
                     0x1F2: 0x1F2, 0x38D: 0x3CD, 0x38E: 0x3CE,
                     0x38F: 0x3CF}


def case_maps(up_in, lo_in):
    def excluded(cp):
        return any(a <= cp <= b for a, b in CASE_EXCLUDE)

    up = {}
    lo = {}
    for cp in range(MAX):
        if excluded(cp):
            continue
        if up_in.get(cp, cp) != cp:
            up[cp] = up_in[cp]
        if lo_in.get(cp, cp) != cp:
            lo[cp] = lo_in[cp]
    for cp, v in CASE_LOWER_ADJUST.items():
        if v == cp:
            lo.pop(cp, None)
        else:
            lo[cp] = v
    return up, lo


def case_ranges(mapping, lo_bound):
    out = []
    for cp in range(lo_bound, MAX):
        tgt = mapping.get(cp, cp)
        if tgt == cp:
            continue
        delta = tgt - cp
        if out and out[-1][1] == cp - 1 and out[-1][2] == delta:
            out[-1][1] = cp
        else:
            out.append([cp, cp, delta])
    return [(a, b, a + d) for a, b, d in out]


def main():
    cat, up_in, lo_in = load_categories()
    eaw = load_widths()
    up_map, lo_map = case_maps(up_in, lo_in)

    def classify(cp):
        c = cat[cp]
        assigned = c != 'Cn'
        m = 0
        if c[0] == 'L':
            m |= A
        if c == 'Lu':
            m |= U
        if c == 'Ll':
            m |= L
        if 0x30 <= cp <= 0x39:
            m |= D
        if c in ('Zs', 'Zl', 'Zp') or cp in (9, 10, 11, 12, 13):
            m |= S
        if assigned and c not in ('Cc', 'Cf', 'Cs'):
            m |= R
        if c == 'Cc' or (c == 'Cf' and cp != 0xfeff):
            m |= C
        if m & R and not (m & S):
            m |= G
        if c[0] == 'P':
            m |= P
        if 0x30 <= cp <= 0x39 or 0x61 <= cp <= 0x66 or 0x41 <= cp <= 0x46:
            m |= X
        if cp in (0x20, 0x09):
            m |= B
        if not assigned or c in ('Cc', 'Cs'):
            w = -1
        elif c in ('Mn', 'Me', 'Cf', 'Zl', 'Zp'):
            w = 0
        elif c == 'Mc':
            w = 2 if eaw.get(cp) in ('W', 'F') else 0
        elif eaw.get(cp) in ('W', 'F'):
            w = 2
        else:
            w = 1
        if 0x1160 <= cp <= 0x11ff:
            w = 0
        if cp in (0xad, 0xfeff):
            w = -1
        if w == 2:
            m |= SW2
        elif w == 1:
            m |= SW1
        elif w == 0:
            m |= SW0
        return m

    def ranges_from(lo, hi):
        out = []
        cur = None
        cur_lo = lo
        for cp in range(lo, hi):
            m = classify(cp)
            if cur is None:
                cur, cur_lo = m, cp
            elif m != cur:
                out.append((cur_lo, cp - 1, cur))
                cur, cur_lo = m, cp
        out.append((cur_lo, hi - 1, cur))
        return [r for r in out if r[2] != 0]

    ranges = ranges_from(0x100, MAX)
    direct = [classify(cp) for cp in range(0x80, 0x100)]

    out = ['/*\n * Sorted, non-overlapping; ___runetype_l() binary-searches this array.\n'
           ' * Regenerate with tools/gen-utf8-ranges.py, do not edit by hand.\n */\n',
           'static const struct {\n\t__darwin_rune_t min, max;\n\t__uint32_t type;\n} utf8_ranges[] = {\n']
    for lo, hi, m in ranges:
        out.append('\t{ 0x%04X, 0x%04X, 0x%08X },\n' % (lo, hi, m))
    out.append('};\n\n/* Latin-1 supplement runes; the direct table holds 0x00..0xFF. */\n')
    out.append('static const __uint32_t utf8_direct[0x80] = {\n')
    for i in range(0, 0x80, 8):
        out.append('\t' + ', '.join('0x%08X' % x for x in direct[i:i + 8]) + ',\n')
    out.append('};\n')
    out.append('/* Case maps for 0x80..0xFF; the direct tables hold 0x00..0xFF. */\n')
    out.append('static const __darwin_rune_t utf8_upper_direct[0x80] = {\n')
    direct_up = [up_map.get(cp, cp) for cp in range(0x80, 0x100)]
    for i in range(0, 0x80, 8):
        out.append('\t' + ', '.join('0x%04X' % x for x in direct_up[i:i + 8]) + ',\n')
    out.append('};\n')
    out.append('static const __darwin_rune_t utf8_lower_direct[0x80] = {\n')
    direct_lo = [lo_map.get(cp, cp) for cp in range(0x80, 0x100)]
    for i in range(0, 0x80, 8):
        out.append('\t' + ', '.join('0x%04X' % x for x in direct_lo[i:i + 8]) + ',\n')
    out.append('};\n')
    for nm, mp in (('utf8_upper_ext', up_map), ('utf8_lower_ext', lo_map)):
        out.append('static const struct {\n\t__darwin_rune_t min, max, map;\n} %s[] = {\n' % nm)
        for a, b, m in case_ranges(mp, 0x100):
            out.append('\t{ 0x%04X, 0x%04X, 0x%04X },\n' % (a, b, m))
        out.append('};\n')

    src = open(TARGET).read()
    begin = '/* BEGIN GENERATED UTF-8 RUNE DATA */'
    end = '/* END GENERATED UTF-8 RUNE DATA */'
    pre = src.split(begin)[0]
    post = src.split(end)[1]
    with open(TARGET, 'w') as f:
        f.write(pre + begin + '\n' + ''.join(out) + end + post)
    print('ranges=%d direct_nonzero=%d case_up=%d case_lo=%d' % (len(ranges), sum(1 for x in direct if x), len(up_map), len(lo_map)))


main()
