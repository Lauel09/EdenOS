#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# C46: audit libc++.1.dylib / libc++abi.dylib / libunwind.dylib against the
# host SDK tbds (arm64-macos): own exports, libc++ reexports of libc++abi.
# Usage: C46-audit.py [sysroot-usr-lib]   (default ../../build/sysroot-C46/usr/lib)
import glob, os, subprocess, sys, yaml

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
SYSROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, '..', '..', 'build', 'sysroot-C46', 'usr', 'lib')
DEFAULT_SDK = '/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk'


def tbd(path):
    t = yaml.safe_load(open(path).read().replace('--- !tapi-tbd', '---', 1))
    exp, reexp = set(), set()
    for sect, dst in (('exports', exp), ('reexports', reexp)):
        for e in t.get(sect) or []:
            if 'arm64-macos' in (e.get('targets') or []):
                dst |= set(e.get('symbols') or [])
                dst |= set(e.get('weak-symbols') or [])
    return {s for s in exp if not s.startswith('$ld$')}, {s for s in reexp if not s.startswith('$ld$')}


def mine(path):
    out = subprocess.run(['nm', '-gU', path], capture_output=True, text=True).stdout
    syms = set()
    for l in out.splitlines():
        f = l.split()
        if not f:
            continue
        s = f[1] if '(indirect' in l else f[-1]
        if not s.startswith('$ld$'):
            syms.add(s)
    return syms


def reexports(path):
    out = subprocess.run(['dyld_info', '-exports', path], capture_output=True, text=True).stdout
    return {l.split()[1] for l in out.splitlines() if 're-export' in l and len(l.split()) > 1}


our_cxx = mine(f'{SYSROOT}/libc++.1.dylib')
our_abi = mine(f'{SYSROOT}/libc++abi.dylib')
our_unw = mine(f'{SYSROOT}/system/libunwind.dylib')
our_re = reexports(f'{SYSROOT}/libc++.1.dylib')
bad = 0
for sdk in sorted(glob.glob('/Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk')):
    cxx_exp, cxx_re = tbd(f'{sdk}/usr/lib/libc++.tbd')
    abi_exp, _ = tbd(f'{sdk}/usr/lib/libc++abi.tbd')
    unw_exp, _ = tbd(f'{sdk}/usr/lib/system/libunwind.tbd')
    m_cxx = sorted(cxx_exp - our_cxx)
    m_re = sorted(cxx_re - our_re)
    m_abi = sorted(abi_exp - our_abi)
    m_unw = sorted(unw_exp - our_unw)
    note = '' if os.path.realpath(sdk) == os.path.realpath(DEFAULT_SDK) else ' (informational)'
    print(f'{os.path.basename(sdk)}: libc++ own missing={len(m_cxx)} reexports missing={len(m_re)} '
          f'libc++abi missing={len(m_abi)} libunwind missing={len(m_unw)}{note}')
    for s in m_cxx: print('  cxx', s)
    for s in m_re: print('  re ', s)
    for s in m_abi: print('  abi', s)
    for s in m_unw: print('  unw', s)
    if not note:
        bad += len(m_cxx) + len(m_re) + len(m_abi) + len(m_unw)
print(f'C46-AUDIT: {"PASS" if bad == 0 else "FAIL"} missing={bad}')
sys.exit(1 if bad else 0)
