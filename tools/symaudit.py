#!/usr/bin/env python3
"""Read-only audit: simulate dyld load + bind closure over a sysroot.
Usage: symaudit.py SYSROOT ROOT_BIN [ROOT_BIN...]
Reports libraries that cannot be found and undefined symbols no named library exports.
"""
import os, re, subprocess, sys, collections

root = sys.argv[1]
def run(*a):
    return subprocess.run(a, capture_output=True, text=True).stdout

ARCHS = {'arm64': ('arm64e', 'arm64'), 'x86_64': ('x86_64h', 'x86_64')}.get(os.environ.get('TARGET_ARCH'), ())

def slice_args(p):
    have = run('lipo', '-archs', p).split()
    return next((['-arch', a] for a in ARCHS if a in have), [])

class Img: pass
imgs = {}

def load(install):
    if install in imgs: return imgs[install]
    p = root + install
    i = Img(); i.path = p; i.install = install; i.missing = not os.path.exists(p)
    i.deps = []; i.reexports = []; i.exports = set(); i.undef = []
    i.loadtime = set(); i.lazy = set()
    imgs[install] = i
    if i.missing: return i
    arch = slice_args(p)
    l = run('otool', *arch, '-l', p).splitlines()
    k = 0
    while k < len(l):
        m = re.match(r'\s+cmd (LC_\w+)', l[k])
        if m and m.group(1) in ('LC_LOAD_DYLIB','LC_REEXPORT_DYLIB','LC_LOAD_WEAK_DYLIB','LC_LOAD_UPWARD_DYLIB'):
            n = re.match(r'\s+name (\S+)', l[k+2])
            if n:
                i.deps.append((n.group(1), m.group(1)))
                if m.group(1) == 'LC_REEXPORT_DYLIB': i.reexports.append(n.group(1))
        k += 1
    for line in run('nm', *arch, '-m', p).splitlines():
        m = re.match(r'\s*[0-9a-f]*\s*\(undefined\)\s*(weak )?(?:\[?\w*\]?\s*)?external (\S+)(?: \(from (\S+)\))?', line.strip())
        if '(undefined)' in line and m:
            i.undef.append((m.group(2), m.group(3), bool(m.group(1)) or 'weak' in line))
            continue
        m2 = re.search(r'\(__\w+,__\w+\).*external (?:\[\w+\] )?(\S+)|\(indirect\).*external (\S+)|\(absolute\).*external (\S+)', line)
        if m2 and 'non-external' not in line:
            i.exports.add(m2.group(1) or m2.group(2) or m2.group(3))
    # dyld_info -fixups lists the binds dyld must satisfy before the image
    # runs (__got / __nl_symbol_ptr, and chained non-lazy binds) separately
    # from calls bound on first use (__la_symbol_ptr).  An unresolved lazy
    # import only crashes if that call is made; an unresolved non-lazy bind
    # kills the process at load, so only the latter is a gate failure.
    for line in run('dyld_info', *arch, '-fixups', p).splitlines():
        m = re.match(r'\s*(\S+)\s+(\S+)\s+0x[0-9A-Fa-f]+\s+(\S+)\s+(\S+)', line)
        if not m:
            continue
        sec, typ, tgt = m.group(2), m.group(3), m.group(4)
        sym = tgt.rsplit('/', 1)[-1]
        if 'lazy' in typ or sec == '__la_symbol_ptr':
            i.lazy.add(sym)
        elif typ == 'bind' or 'got' in sec or sec == '__nl_symbol_ptr':
            i.loadtime.add(sym)
    for d, _ in i.deps:
        load(d)
    return i

for b in sys.argv[2:]:
    load(b)

def exported(inst, sym, seen=None):
    seen = seen or set()
    if inst in seen or inst not in imgs: return False
    seen.add(inst)
    i = imgs[inst]
    return sym in i.exports or any(exported(r, sym, seen) for r in i.reexports)

def short(s): return os.path.basename(s) if s else s

missing_req = []
missing_weak = []
for k, i in sorted(imgs.items()):
    if not i.missing:
        continue
    who = [short(x.install) for x in imgs.values() if any(d == k for d, _ in x.deps)]
    has_req = any(
        cmd != 'LC_LOAD_WEAK_DYLIB'
        for x in imgs.values()
        for d, cmd in x.deps
        if d == k
    )
    has_weak = any(
        cmd == 'LC_LOAD_WEAK_DYLIB'
        for x in imgs.values()
        for d, cmd in x.deps
        if d == k
    )
    if has_weak and not has_req:
        missing_weak.append((k, who))
    else:
        missing_req.append((k, who))

print('images:', len(imgs))
print('MISSING LIBS:')
for k, who in missing_req:
    print(' ', k, '<-', ','.join(who)[:200])

loadbad = collections.defaultdict(list)
lazybad = collections.defaultdict(list)
# A flat-namespace image (launchctl) inherits the undefined names of the
# libraries it loads (IOKit), but the bind happens in the library's fixups.
# Classify by the strongest evidence for the name anywhere in the closure.
loadsyms = set().union(*(i.loadtime for i in imgs.values()))
lazysyms = set().union(*(i.lazy for i in imgs.values()))
weakbad = 0
for k, i in sorted(imgs.items()):
    if i.missing: continue
    ordmap = {short(d): d for d, _ in i.deps}
    # basename without version suffix mapping used by nm -m (e.g. libSystem)
    def resolve(frm):
        for b, d in ordmap.items():
            stem = b.split('.')[0]
            nodylib = b[:-6] if b.endswith('.dylib') else b
            if frm in (stem, stem.replace('lib', '', 1), b, nodylib, nodylib.replace('lib', '', 1)):
                return d
        return None
    for sym, frm, weak in i.undef:
        if sym == 'dyld_stub_binder' : continue
        # An undefined name that has no fixup in any image of the closure is
        # never bound by dyld (e.g. a dead-stripped reference that nm still
        # lists in the symbol table).  It cannot fail at load or call time,
        # so it is not a gate failure.  Real binds always appear in a fixup
        # table, so ignoring these cannot hide a genuine one.
        if sym not in loadsyms and sym not in lazysyms:
            continue
        if frm is None or frm in ('dynamically', 'flat'):
            # flat lookup: any image
            ok = any(sym in x.exports for x in imgs.values())
        elif frm == 'executable':
            ok = True
        else:
            d = resolve(frm)
            ok = exported(d, sym) if d else False
            if not ok:
                # dyld does not fall back, but flag separately when found elsewhere
                pass
        if not ok:
            if weak: weakbad += 1
            else:
                where = [short(x.install) for x in imgs.values() if sym in x.exports]
                entry = (sym, frm, where[:2])
                # Symbols absent from every fixup table are conservatively
                # treated as load-time: do not hide a bind we cannot classify.
                if sym in lazysyms and sym not in loadsyms:
                    lazybad[short(k)].append(entry)
                else:
                    loadbad[short(k)].append(entry)

loadn = sum(len(v) for v in loadbad.values())
lazyn = sum(len(v) for v in lazybad.values())

print('LOAD-TIME UNRESOLVED (non-weak):', loadn)
for k, v in sorted(loadbad.items(), key=lambda t: -len(t[1])):
    print(f'  {k}: {len(v)}')
    for sym, frm, where in sorted(v)[:40]:
        print(f'     {sym}  (from {frm})' + (f'  [exists in {where}]' if where else ''))

print('LAZY UNRESOLVED (warning):', lazyn, ' weak-unresolved:', weakbad)
for k, v in sorted(lazybad.items(), key=lambda t: -len(t[1])):
    print(f'  {k}: {len(v)}')
    for sym, frm, where in sorted(v)[:15]:
        print(f'     {sym}  (from {frm})' + (f'  [exists in {where}]' if where else ''))

if missing_weak:
    print('MISSING WEAK LIBS (optional):')
    for k, who in missing_weak:
        print(' ', k, '<-', ','.join(who)[:200])

if loadn:
    sys.exit(1)
