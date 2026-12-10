#!/usr/bin/env python3
"""Y7: accurate libSystem ABI audit.

`abidiff.py` (tools/, not owned by Y7) mis-parses Mach-O *indirect* symbols:
`nm -gU` prints `I _strcmp (indirect for __platform_strcmp)`, and its parser
takes the last whitespace token (`__platform_strcmp)`) instead of `_strcmp`.
It also compares Apple's umbrella libSystem.B.tbd against our 24-symbol stub
without following LC_REEXPORT_DYLIB, inflating the umbrella "missing" count.

This tool fixes both: it walks our libSystem re-export closure with a correct
export parser and diffs against Apple's SDK libSystem.B.tbd. It also ranks the
resulting true gaps by how often host /bin and /usr/bin x86_64 slices import
them, so the backlog ("top 30 most-called missing exports") is grounded.

Usage: Y7-libsystem-audit.py SYSROOT [--rank N] [--host] [--json OUT]
"""
import argparse
import collections
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, ROOT + "/tools")
from abidiff import parse_tbd  # Apple's .tbd reader (read-only reuse)

SDK = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"
UMBRELLA_TBD = SDK + "/usr/lib/libSystem.B.tbd"
UMBRELLA_INSTALL = "/usr/lib/libSystem.B.dylib"


def run(*a):
    try:
        return subprocess.run(a, capture_output=True, text=True).stdout
    except OSError:
        return ""


def exports_of(path):
    """All externally-visible symbol names defined/re-exported by a dylib.

    Handles defined (T/D/B/A...), indirect (I _x (indirect for _y)) and
    re-exported (from libfoo) lines. `nm -gU` omits undefined externals, so
    those do not appear; we still guard against `U`/`undefined` explicitly.
    """
    syms = set()
    for line in run("nm", "-gU", path).splitlines():
        parts = line.split()
        if not parts:
            continue
        kind = parts[0]
        if kind in ("U", "u") or "undefined" in line:
            continue
        if len(parts) >= 2 and parts[1].startswith("_") and " " not in parts[1]:
            syms.add(parts[1])
            continue
        if len(parts) >= 3 and parts[-1].startswith("_") and ")" not in parts[-1]:
            syms.add(parts[-1])
    return syms


def install_names(path):
    """(id, [reexport install names]) from LC_ID_/LC_REEXPORT_DYLIB."""
    lines = run("otool", "-l", path).splitlines()
    ident = None
    reexports = []
    for i, line in enumerate(lines):
        m = re.search(r"cmd (LC_ID_DYLIB|LC_REEXPORT_DYLIB)", line)
        if not m:
            continue
        name = None
        for nxt in lines[i + 1:i + 6]:
            nm = re.search(r"\bname\s+(\S+)", nxt)
            if nm:
                name = nm.group(1)
                break
        if not name:
            continue
        if m.group(1) == "LC_ID_DYLIB":
            ident = name
        else:
            reexports.append(name)
    return ident, reexports


def provided_closure(sysroot):
    """Install name -> export set over every libSystem-family dylib, plus the
    transitive re-export closure of the umbrella."""
    dylibs = {}
    for dirpath, _dirs, files in os.walk(sysroot):
        for fn in files:
            if not fn.endswith(".dylib"):
                continue
            p = os.path.join(dirpath, fn)
            if os.path.islink(p) or not os.path.isfile(p):
                continue
            ident, rex = install_names(p)
            if ident:
                dylibs.setdefault(ident, (p, rex))
    provided = set()
    seen = set()

    def visit(install):
        if install in seen or install not in dylibs:
            return
        seen.add(install)
        p, rex = dylibs[install]
        provided.update(exports_of(p))
        for r in rex:
            visit(r)

    visit(UMBRELLA_INSTALL)
    # Also fold in every standalone system dylib (some binaries link sublibs
    # directly, and Apple's umbrella tbd covers their symbols too).
    for install in list(dylibs):
        if install.startswith("/usr/lib/"):
            visit(install)
    return provided, seen


def host_frequency():
    cnt = collections.Counter()
    for d in ("/bin", "/usr/bin"):
        if not os.path.isdir(d):
            continue
        for name in os.listdir(d):
            p = os.path.join(d, name)
            if not os.path.isfile(p) or os.path.islink(p):
                continue
            for line in run("nm", "-u", "-arch", "x86_64", p).splitlines():
                s = line.strip()
                if s.startswith("_") and " " not in s:
                    cnt[s] += 1
    return cnt


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("sysroot")
    ap.add_argument("--rank", type=int, default=40)
    ap.add_argument("--host", action="store_true", help="rank by host-binary imports")
    ap.add_argument("--json", default=None)
    args = ap.parse_args()

    _install, expected = parse_tbd(UMBRELLA_TBD)
    provided, closure = provided_closure(args.sysroot)
    missing = sorted(expected - provided)
    print("# SDK libSystem.B exports:", len(expected))
    print("# our re-export closure: %d dylibs, %d exports" % (len(closure), len(provided)))
    print("# TRUE missing libSystem exports:", len(missing))

    if args.json:
        import json
        with open(args.json, "w") as fh:
            json.dump(sorted(missing), fh, indent=0)

    if args.host:
        cnt = host_frequency()
        ranked = [(cnt[s], s) for s in missing if cnt[s] > 0]
        ranked.sort(key=lambda t: (-t[0], t[1]))
        print("# missing exports imported by host bins:", len(ranked))
        print("=== TOP %d MOST-CALLED MISSING (count symbol) ===" % args.rank)
        for n, s in ranked[:args.rank]:
            print("%5d  %s" % (n, s))
    else:
        for s in missing[:args.rank]:
            print(s)


if __name__ == "__main__":
    main()
