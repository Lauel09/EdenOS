#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Per-symbol re-export audit for the Cocoa/ApplicationServices/CoreServices umbrellas.

Compares the host SDK .tbd closure of each umbrella with the staged sysroot
dylibs: umbrella identity (install name, versions), re-export edge set, the
umbrella's own exported symbols, and per-owner symbol coverage.  Writes the
symbol lists the F25 probe checks at runtime.

Usage: F25-reexport-audit.py [--sysroot DIR] [--out DIR] [--sdk DIR]
"""

import argparse
import os
import re
import subprocess
import sys

UMBRELLAS = ["Cocoa", "ApplicationServices", "CoreServices"]
REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DYLD_INFO = "/usr/bin/dyld_info"


def tbd_docs(text):
    docs = []
    for chunk in re.split(r"(?m)^---[^\n]*$", text):
        m = re.search(r"install-name:\s*'([^']+)'", chunk)
        if not m:
            continue
        doc = {"install_name": m.group(1), "exports": set(),
               "reexports": set(), "objc_classes": set(), "libs": []}
        m = re.search(r"(?m)^current-version:\s*([\d.]+)", chunk)
        doc["current"] = m.group(1) if m else None
        m = re.search(r"(?m)^compatibility-version:\s*([\d.]+)", chunk)
        doc["compat"] = m.group(1) if m else None
        m = re.search(r"(?ms)^reexported-libraries:(.*?)(?=^\S|\Z)", chunk)
        if m:
            for libs in re.findall(r"(?ms)libraries:\s*\[(.*?)\]", m.group(1)):
                doc["libs"] += [x.strip().strip("'") for x in libs.split(",") if x.strip()]
        for key, field in (("exports", "exports"), ("reexports", "reexports")):
            sec = re.search(r"(?ms)^%s:(.*?)(?=^\S|\Z)" % key, chunk)
            if not sec:
                continue
            body = sec.group(1)
            for block in re.findall(r"(?ms)symbols:\s*\[(.*?)\]", body):
                doc[field] |= {x.strip() for x in block.split(",") if x.strip()}
            for block in re.findall(r"(?ms)objc-classes:\s*\[(.*?)\]", body):
                doc["objc_classes"] |= {x.strip() for x in block.split(",") if x.strip()}
        docs.append(doc)
    return docs


def sdk_index(sdk):
    index = {}
    roots = [os.path.join(sdk, "System/Library/Frameworks"),
             os.path.join(sdk, "System/Library/PrivateFrameworks"),
             os.path.join(sdk, "usr/lib")]
    seen = set()
    for root in roots:
        for dirpath, dirnames, filenames in os.walk(root):
            if dirpath.count(os.sep) - root.count(os.sep) > 3:
                dirnames[:] = []
                continue
            for name in filenames:
                if not name.endswith(".tbd"):
                    continue
                path = os.path.join(dirpath, name)
                real = os.path.realpath(path)
                if real in seen:
                    continue
                seen.add(real)
                try:
                    with open(path, errors="replace") as fh:
                        for doc in tbd_docs(fh.read()):
                            index.setdefault(doc["install_name"], doc)
                except OSError:
                    continue
    return index


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True).stdout


def normver(v):
    parts = [int(x) for x in re.findall(r"\d+", v or "0")]
    while len(parts) < 3:
        parts.append(0)
    return tuple(parts[:3])


_FACTS_CACHE = {}


def macho_facts(path):
    if path in _FACTS_CACHE:
        return _FACTS_CACHE[path]
    facts = _macho_facts(path)
    _FACTS_CACHE[path] = facts
    return facts


def _macho_facts(path):
    facts = {"id": None, "current": None, "compat": None, "reexports": [], "exports": set(),
             "reexported_symbols": set()}
    load = run([DYLD_INFO, "-load_commands", path])
    if not load.strip():
        return None
    mode, last = None, None
    for line in load.splitlines():
        s = line.strip()
        if s.startswith("cmd: LC_ID_DYLIB"):
            mode = "id"
            continue
        if s.startswith("cmd: LC_REEXPORT_DYLIB"):
            mode = "reexport"
            continue
        if s.startswith("cmd: "):
            mode = None
            continue
        m = re.match(r'name:\s*"?([^"]+)"?', s)
        if m and mode:
            last = m.group(1)
            if mode == "id":
                facts["id"] = last
            else:
                facts["reexports"].append(last)
            continue
        m = re.match(r"cur-vers:\s*(\S+)", s)
        if m and mode == "id":
            facts["current"] = m.group(1)
        m = re.match(r"compat-vers:\s*(\S+)", s)
        if m and mode == "id":
            facts["compat"] = m.group(1)
    for line in run([DYLD_INFO, "-exports", path]).splitlines():
        line = line.strip()
        if line.startswith("offset"):
            continue
        if "[absolute]" in line:
            continue
        m = re.search(r"(?:\[re-export\]\s+)?(_[A-Za-z0-9_$.]+)", line)
        if m:
            facts["exports"].add(m.group(1))
            if "[re-export]" in line:
                facts["reexported_symbols"].add(m.group(1))
    return facts


def closure(facts_of, roots):
    syms, seen, queue = set(), set(), list(roots)
    while queue:
        lib = queue.pop(0)
        if lib in seen:
            continue
        seen.add(lib)
        facts = facts_of(lib)
        if not facts:
            continue
        syms |= facts["exports"]
        queue.extend(facts["reexports"])
    return syms


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sysroot", default=os.path.join(REPO, "..", "..", "build", "sysroot-F25"))
    ap.add_argument("--out", default=os.path.join(REPO, "out", "F25"))
    ap.add_argument("--sdk", default=None)
    args = ap.parse_args()
    sdk = args.sdk or run(["xcrun", "--show-sdk-path"]).strip()
    sysroot = os.path.abspath(args.sysroot)
    outdir = os.path.abspath(args.out)
    os.makedirs(outdir, exist_ok=True)
    index = sdk_index(sdk)
    report, coverage = [], []
    status = 0

    def w(s=""):
        report.append(s)

    for name in UMBRELLAS:
        host_docs = [d for d in index.values() if os.path.basename(d["install_name"]) == name
                     and d["install_name"].startswith("/System/Library/Frameworks/%s.framework" % name)]
        host = host_docs[0]
        host_rt = macho_facts(host["install_name"]) or {}
        guest = macho_facts(sysroot + host["install_name"])
        w("== %s" % name)
        if not guest:
            w("  guest: ABSENT %s" % (sysroot + host["install_name"]))
            status = 1
            continue
        ok_id = guest["id"] == host["install_name"]
        ok_ver = normver(guest["current"]) == normver(host_rt.get("current")) and \
            normver(guest["compat"]) == normver(host_rt.get("compat"))
        w("  install-name host=%s guest=%s %s" % (host["install_name"], guest["id"], "OK" if ok_id else "MISMATCH"))
        w("  version host=%s/%s guest=%s/%s %s" % (host_rt.get("current"), host_rt.get("compat"),
                                                   guest["current"], guest["compat"], "OK" if ok_ver else "MISMATCH"))
        status |= 0 if ok_id else 1
        status |= 0 if ok_ver else 1
        hlibs, glibs = set(host["libs"]), set(guest["reexports"])
        missing, extra = sorted(hlibs - glibs), sorted(glibs - hlibs)
        w("  re-exports host=%d guest=%d missing=%d extra=%d %s" % (
            len(hlibs), len(glibs), len(missing), len(extra), "OK" if not missing and not extra else "MISMATCH"))
        for lib in missing:
            w("    missing %s" % lib)
        for lib in extra:
            w("    extra %s" % lib)
        status |= 0 if not missing and not extra else 1
        host_direct = host_rt.get("exports", set()) - host_rt.get("reexported_symbols", set())
        own_missing = sorted(host_rt.get("exports", set()) - guest["exports"])
        own_extra = sorted(guest["exports"] - host_rt.get("exports", set()))
        re_missing = sorted(host_rt.get("reexported_symbols", set()) - guest["reexported_symbols"])
        tbd_own = host["exports"]
        w("  own exports host-direct=%d host-tbd=%d guest=%d missing=%d extra=%d reexport-missing=%d %s" % (
            len(host_direct), len(tbd_own), len(guest["exports"]),
            len(own_missing), len(own_extra), len(re_missing),
            "OK" if not own_missing and not own_extra and not re_missing else "MISMATCH"))
        if host_rt.get("reexported_symbols"):
            w("    host-runtime re-export entries not in tbd: %d" % len(host_rt["reexported_symbols"]))
        for sym in own_missing:
            w("    missing %s" % sym)
        for sym in own_extra:
            w("    extra %s" % sym)
        for sym in re_missing:
            w("    missing re-export %s" % sym)
        status |= 0 if not own_missing and not own_extra and not re_missing else 1

        host_closure = closure(lambda lib: macho_facts(lib), host["libs"])
        guest_closure = closure(lambda lib: macho_facts(sysroot + lib), guest["reexports"]) | guest["exports"]
        declared, owner_of = set(), {}
        queue, seen = list(host["libs"]), set()
        while queue:
            lib = queue.pop(0)
            if lib in seen:
                continue
            seen.add(lib)
            doc = index.get(lib)
            if doc is None:
                continue
            owner = os.path.basename(doc["install_name"]).replace(".framework", "")
            for sym in doc["exports"] | doc["reexports"]:
                declared.add(sym)
                owner_of.setdefault(sym, owner)
            queue.extend(doc["libs"])
        per_owner = {}
        for sym in declared:
            d = per_owner.setdefault(owner_of[sym], [0, 0])
            d[0] += 1
            if sym in guest_closure:
                d[1] += 1
        w("  per-symbol: host-tbd-closure=%d host-runtime-closure=%d guest-closure=%d resolved=%d real-gap=%d" % (
            len(declared), len(host_closure), len(guest_closure),
            sum(1 for s in declared if s in guest_closure),
            sum(1 for s in declared if s not in guest_closure)))
        for owner in sorted(per_owner):
            tot, got = per_owner[owner]
            w("    %-22s host=%-6d guest=%-6d gap=%d" % (owner, tot, got, tot - got))
            coverage.append((name, owner, tot, got))
        for listname, syms in ((("%s-host-resolve.txt" % name), host_closure),
                               (("%s-guest-resolve.txt" % name), guest_closure),
                               (("%s-own.txt" % name), host_rt.get("exports", set())),
                               (("%s-common.txt" % name), host_closure & guest_closure)):
            with open(os.path.join(outdir, listname), "w") as fh:
                fh.write("\n".join(sorted(syms)) + "\n")

    w("")
    w("RESULT: %s" % ("PASS" if status == 0 else "FAIL"))
    text = "\n".join(report) + "\n"
    with open(os.path.join(outdir, "reexport-audit.txt"), "w") as fh:
        fh.write(text)
    with open(os.path.join(outdir, "coverage.tsv"), "w") as fh:
        fh.write("umbrella\towner\thost\tguest\n")
        for row in coverage:
            fh.write("\t".join(str(x) for x in row) + "\n")
    sys.stdout.write(text)
    return status


if __name__ == "__main__":
    sys.exit(main())
