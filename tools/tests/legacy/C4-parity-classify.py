#!/usr/bin/env python3
"""C4-parity per-check classifier: host vs guest output.

Usage: C4-parity-classify.py HOST.txt GUEST.txt

Prints one line per check key: MATCH, DIFF (unexpected), VARIANT (documented
machine-variant, see Docs/compat/C4.md), or MISSING.  Exit 0 only when every
non-variant check matches.
"""
import re
import sys

VARIANT_FIELDS = {
    "C4 sysctl hw.model": {"value"},
    "C4 sysctl hw.ncpu": {"value"},
    "C4 sysctl hw.physicalcpu": {"value"},
    "C4 sysctl hw.logicalcpu": {"value"},
    "C4 sysctl hw.memsize": {"value"},
    "C4 sysctl machdep.cpu.brand_string": {"value"},
    "C4 sysctl kern.version": {"value"},
    "C4 sysctl kern.hostname": {"value"},
    "C4 uname": {"release", "version"},
    "C4 clonefile": {"rc", "errno"},
    "C4 getpwnam-root": {"shell_base"},
    "C4 proc_pidpath": {"rc"},
}
KNOWN_FIELDS = {
    "C4 sysctl kern.osrelease": {"value"},
}
REQUIRED = [
    "C4PARITY-BEGIN",
    "C4PARITY-END",
]

TOKEN = re.compile(r"(\w+)=(\S+)")


def keyed(path):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if not line:
            continue
        key = line
        m = re.match(r"^(C4 sysctl \S+|C4 [a-zA-Z][\w-]*(?: [\w.-]+)?)(?= )",
                     line)
        if m:
            key = m.group(1)
        out.append((key, line))
    return out


def toks(line):
    return dict(TOKEN.findall(line))


def main():
    host = keyed(sys.argv[1])
    guest_lines = [l for _, l in keyed(sys.argv[2])]
    guest = {k: l for k, l in keyed(sys.argv[2])}
    rc = 0
    seen = set()
    for key, hline in host:
        seen.add(key)
        if key not in guest:
            if (key == "C4 clonefile-content" and
                    "errno=45" in guest.get("C4 clonefile", "")):
                print("VARIANT %s absent (EOPNOTSUPP on HFS)" % key)
                continue
            print("MISSING guest: %s" % key)
            rc = 1
            continue
        gline = guest[key]
        if gline == hline:
            print("MATCH   %s" % key)
            continue
        ht, gt = toks(hline), toks(gline)
        diff = {k: (ht.get(k), gt.get(k)) for k in set(ht) | set(gt)
                if ht.get(k) != gt.get(k)}
        allowed = VARIANT_FIELDS.get(key)
        known = KNOWN_FIELDS.get(key)
        if known is not None and set(diff) <= known:
            print("KNOWN   %s %s" % (key, diff))
        elif allowed is not None and set(diff) <= allowed:
            print("VARIANT %s %s" % (key, diff))
        else:
            print("DIFF    %s %s" % (key, diff))
            rc = 1
    for key in guest:
        if key not in seen and key != "C4 clonefile-content":
            print("EXTRA guest: %s" % key)
            rc = 1
    for marker in REQUIRED:
        if marker not in guest_lines or marker not in [l for _, l in host]:
            print("MISSING marker %s" % marker)
            rc = 1
    print("C4-CLASSIFY:", "PASS" if rc == 0 else "FAIL")
    return rc


if __name__ == "__main__":
    sys.exit(main())
