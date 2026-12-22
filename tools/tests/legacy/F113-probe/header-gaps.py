#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import os, re, sys

HDR_DIR = sys.argv[1]
LOCAL = sys.argv[2]

def parse_surface(path):
    sup = {}
    meth = {}
    with open(path, errors='replace') as f:
        for line in f:
            p = line.rstrip('\n').split(' ', 3)
            if p[0] == 'CLASS' and len(p) >= 2:
                name = p[1]
                m = re.search(r'super=(\S+)', line)
                sup[name] = m.group(1) if m else 'nil'
            elif p[0] == 'M' and len(p) >= 3:
                sel = p[2]
                if sel[:1] in ('-', '+'):
                    sel = sel[1:]
                meth.setdefault(p[1], set()).add(sel)
    return sup, meth

def all_methods(cls, sup, meth, cache):
    if cls in cache:
        return cache[cls]
    s = set(meth.get(cls, ()))
    parent = sup.get(cls)
    if parent and parent != 'nil':
        s |= all_methods(parent, sup, meth, cache)
    cache[cls] = s
    return s

def selector_of(decl):
    d = decl.strip()
    if d.startswith('-') or d.startswith('+'):
        body = d[1:].strip()
        body = re.sub(r'^\([^)]*\)', '', body).strip()
        if ':' not in body:
            return re.split(r'[\s;]', body)[0]
        parts = re.findall(r'([A-Za-z_][A-Za-z0-9_]*)\s*:', body)
        return ''.join(p + ':' for p in parts)
    return None

def parse_headers(d):
    decl = {}
    for fn in sorted(os.listdir(d)):
        if not fn.endswith('.h'):
            continue
        if 'Private' in fn or fn.endswith('+Private.h'):
            continue
        cur = None
        kind = None
        with open(os.path.join(d, fn), errors='replace') as f:
            for line in f:
                line = line.rstrip('\n')
                m = re.match(r'\s*@interface\s+([A-Za-z_][A-Za-z0-9_]*)', line)
                if m:
                    cur = m.group(1); kind = 'interface'; continue
                m = re.match(r'\s*@protocol\s+([A-Za-z_][A-Za-z0-9_]*)', line)
                if m:
                    cur = m.group(1); kind = 'protocol'; continue
                if re.match(r'\s*@end', line):
                    cur = None; continue
                if kind == 'interface' and cur and re.match(r'\s*[-+]\s*\(', line) and line.rstrip().endswith(';'):
                    sel = selector_of(line)
                    if sel:
                        decl.setdefault(cur, set()).add(sel)
    return decl

sup, meth = parse_surface(LOCAL)
cache = {}
decl = parse_headers(HDR_DIR)
rows = []
for cls, sels in decl.items():
    if cls not in sup:
        continue
    have = all_methods(cls, sup, meth, cache)
    miss = sorted(sels - have)
    if miss:
        rows.append((len(miss), cls, miss))
rows.sort(key=lambda r: (-r[0], r[1]))
print('classes with public-header gaps: %d' % len(rows))
for n, cls, miss in rows:
    print('CLASS %s missing=%d' % (cls, n))
    for s in miss:
        print('  %s' % s)
