#!/usr/bin/env python3
"""Compare the symbols exported by ravynOS dylibs against Apple's SDK .tbd files.

For every dylib in a sysroot we read its LC_ID_DYLIB install name, locate the
SDK .tbd with the same install name, and diff the x86_64 export sets:

  missing   - Apple exports it, we do not (binary-compatibility gap)
  extra     - we export it, Apple does not
  elsewhere - we export it here, but Apple's tbd places it in another library

Ground truth is the Apple SDK at /Library/Developer/CommandLineTools/SDKs/
MacOSX.sdk.  Only the x86_64-macos target is considered, since ravynOS is
x86_64-only.

Usage:
  abidiff.py SYSROOT [--sdk SDK] [--csv OUT.csv] [--details OUT.csv] [-q]

The default SYSROOT is ../build/sysroot relative to the source tree.
"""
import argparse
import os
import re
import subprocess
import sys


def run(*args):
    try:
        return subprocess.run(args, capture_output=True, text=True).stdout
    except OSError:
        return ""


# --------------------------------------------------------------------------
# .tbd parsing
# --------------------------------------------------------------------------
def _list_items(text):
    """Split a tbd bracket list into items, dropping optional quotes."""
    return [x.strip().strip("'\"") for x in text.split(",") if x.strip()]


def norm_install(install):
    """Normalize framework version letters so ravyn's Versions/A matches
    Apple's Versions/C (or B) for the same framework."""
    return re.sub(r"/Versions/[A-Za-z]/", "/Versions/X/", install or "")


def parse_tbd(path):
    """Return (install_name, symbols_set) for the x86_64-macos target."""
    try:
        with open(path, "r", errors="replace") as fh:
            lines = fh.read().splitlines()
    except OSError:
        return None, set()

    install = None
    for line in lines:
        m = re.match(r"\s*install-name:\s*'([^']*)'", line)
        if m:
            install = m.group(1)
            break

    syms = set()
    # A tbd may hold multiple `--- !tapi-tbd` documents; scanning every
    # `- targets:` block and keeping the ones with x86_64-macos covers all of
    # them uniformly.
    for i, line in enumerate(lines):
        if not re.match(r"\s*-\s+targets:", line):
            continue
        # Collect this block up to the next `- targets:` or top-level key.
        block = [line]
        for nxt in lines[i + 1:]:
            if re.match(r"\s*-\s+targets:", nxt) or re.match(r"^[A-Za-z]", nxt):
                break
            block.append(nxt)
        text = "\n".join(block)
        tm = re.search(r"targets:\s*\[(.*?)\]", text, re.S)
        if not tm or "x86_64-macos" not in _list_items(tm.group(1)):
            continue
        for key in ("symbols", "weak-symbols"):
            sm = re.search(r"\b%s:\s*\[(.*?)\]" % key, text, re.S)
            if not sm:
                continue
            for raw in _list_items(sm.group(1)):
                s = normalize_tbd_symbol(raw)
                if s:
                    syms.add(s)
    return install, syms


def normalize_tbd_symbol(s):
    # Resolver hints: R<ordinal>$_foo means "resolve foo from dylib ordinal".
    s = re.sub(r"^R\d+\$", "", s)
    # $ld$...$ symbols are linker-only aliases, not real exports.
    if s.startswith("$ld$"):
        return None
    if not s.startswith("_"):
        return None
    return s


def build_sdk_index(sdk):
    """install_name -> (tbd_relative_path, symbols) for every tbd."""
    index = {}
    for dirpath, _dirs, files in os.walk(sdk):
        for fn in files:
            if not fn.endswith(".tbd"):
                continue
            full = os.path.join(dirpath, fn)
            install, syms = parse_tbd(full)
            if install and syms:
                entry = (os.path.relpath(full, sdk), syms)
                index[install] = entry
                index.setdefault(norm_install(install), entry)
    return index


# --------------------------------------------------------------------------
# Ravyn dylib discovery / export extraction
# --------------------------------------------------------------------------
def install_name_of(path):
    out = run("otool", "-l", path)
    lines = out.splitlines()
    for i, line in enumerate(lines):
        if "cmd LC_ID_DYLIB" in line:
            for nxt in lines[i + 1:i + 6]:
                m = re.search(r"\bname\s+(\S+)", nxt)
                if m:
                    return m.group(1)
    return None


def is_dylib(path):
    if os.path.islink(path) or not os.path.isfile(path):
        return False
    if file_is_macho(path):
        return install_name_of(path) is not None
    return False


def file_is_macho(path):
    out = run("file", "-b", path)
    return out.startswith("Mach-O")


def ravyn_dylibs(sysroot):
    found = {}
    for dirpath, _dirs, files in os.walk(sysroot):
        for fn in files:
            if not fn.endswith(".dylib"):
                continue
            p = os.path.join(dirpath, fn)
            # Skip debug/backups and duplicate symlinks.
            if fn.endswith((".bak", ".debug", ".full")):
                continue
            if is_dylib(p):
                found[install_name_of(p)] = p
    # Framework versioned binaries (e.g. CoreFoundation.framework/Versions/A/CoreFoundation)
    # W4: Apple ships SkyLight as a PrivateFramework, so scan that tree too.
    for fwrel in ("System/Library/Frameworks", "System/Library/PrivateFrameworks"):
        fwroot = os.path.join(sysroot, *fwrel.split("/"))
        if not os.path.isdir(fwroot):
            continue
        for dirpath, _dirs, files in os.walk(fwroot):
            for fn in files:
                p = os.path.join(dirpath, fn)
                if "/Versions/" in p and is_dylib(p):
                    inst = install_name_of(p)
                    if inst:
                        found.setdefault(inst, p)
    return found


def exports_of(path):
    syms = set()
    out = run("nm", "-gU", path)
    for line in out.splitlines():
        # Defined externals look like: 0000000000001ab0 T _foo
        parts = line.split()
        if len(parts) < 3:
            continue
        last = parts[-1]
        if last.startswith("_"):
            syms.add(last)
    return syms


# --------------------------------------------------------------------------
# Main
# --------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("sysroot", nargs="?", default="../build/sysroot")
    ap.add_argument("--sdk", default="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk")
    ap.add_argument("--csv", default="out/w4-abidiff.csv")
    ap.add_argument("--details", default="out/w4-abidiff-details.csv")
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args()

    if not os.path.isdir(args.sysroot):
        sys.exit("abidiff: sysroot not found: %s" % args.sysroot)
    sdk = os.path.realpath(args.sdk)

    sdk_index = build_sdk_index(sdk)
    if not args.quiet:
        print("SDK: %s (%d tbd install names)" % (sdk, len(sdk_index)))

    dylibs = ravyn_dylibs(args.sysroot)
    if not args.quiet:
        print("ravyn dylibs: %d" % len(dylibs))

    owner = {}
    for install, (_rel, syms) in sdk_index.items():
        n = norm_install(install)
        for s in syms:
            owner.setdefault(s, set()).add(n)

    rows = []
    detail = []
    matched = 0
    for install in sorted(dylibs):
        path = dylibs[install]
        ours = exports_of(path)
        entry = sdk_index.get(install) or sdk_index.get(norm_install(install))
        if entry is None:
            rows.append((os.path.basename(path), install, "", len(ours), "", "", "", "NO SDK TBD"))
            continue
        matched += 1
        rel, expected = entry
        missing = sorted(expected - ours)
        extra = sorted(ours - expected)
        # "elsewhere": we export a symbol Apple puts in a different library.
        elsewhere = []
        for s in extra:
            others = owner.get(s, set()) - {norm_install(install)}
            if others:
                elsewhere.append((s, ",".join(sorted(others))))
        rows.append((
            rel, install, len(expected), len(ours),
            len(missing), len(extra), len(elsewhere), "",
        ))
        for s in missing:
            detail.append((rel, "missing", s, ""))
        for s in extra:
            detail.append((rel, "extra", s, ""))
        for s, who in elsewhere:
            detail.append((rel, "elsewhere", s, who))

    os.makedirs(os.path.dirname(os.path.abspath(args.csv)), exist_ok=True)
    with open(args.csv, "w") as fh:
        fh.write("sdk_tbd,install_name,sdk_exports,ravyn_exports,missing,extra,elsewhere,note\n")
        for r in rows:
            fh.write(",".join('"%s"' % c for c in r) + "\n")
    with open(args.details, "w") as fh:
        fh.write("sdk_tbd,status,symbol,apple_owner\n")
        for r in detail:
            fh.write(",".join('"%s"' % c for c in r) + "\n")

    total_missing = sum(r[4] for r in rows if isinstance(r[4], int))
    total_extra = sum(r[5] for r in rows if isinstance(r[5], int))
    total_elsewhere = sum(r[6] for r in rows if isinstance(r[6], int))
    print("matched dylibs: %d / %d" % (matched, len(dylibs)))
    print("MISSING: %d  EXTRA: %d  ELSEWHERE: %d" % (
        total_missing, total_extra, total_elsewhere))
    # W4 (SkyLight boundary): always print the SkyLight missing count, even
    # when SkyLight is not in the top-12 table.  This is the number the
    # w4-abidiff-gate.sh gate reports and tracks over the sprint.
    sky = [r for r in rows if '/SkyLight.framework/' in r[1] and isinstance(r[4], int)]
    if sky:
        r = sky[0]
        print("SkyLight ABI: sdk=%s ours=%s missing=%s extra=%s" %
              (r[2], r[3], r[4], r[5]))
    else:
        print("SkyLight ABI: not found in sysroot")
    worst = sorted((r for r in rows if isinstance(r[4], int)),
                   key=lambda r: -r[4])[:12]
    if not args.quiet:
        print("\nTop libraries by missing exports:")
        print("  %-40s %7s %7s %7s" % ("sdk_tbd", "sdk", "ours", "miss"))
        for r in worst:
            print("  %-40s %7s %7s %7d" % (r[0], r[2], r[3], r[4]))
        print("\nCSV: %s\nDetails: %s" % (args.csv, args.details))
    return 0


if __name__ == "__main__":
    sys.exit(main())
