#!/usr/bin/env python3
"""C12-parity per-check classifier: host vs guest output.

Usage: C12-parity-classify.py HOST.txt GUEST.txt

Prints one line per check key: MATCH, VARIANT (documented file-system or
machine difference, see Docs/compat/C12.md), KNOWN (documented OS gap) or
DIFF (unexpected).  Exit 0 only when no DIFF/MISSING/EXTRA remains.
"""
import re
import sys

# Fields allowed to differ because the guest root is HFS and the host is APFS:
# HFS has no vnop_clonefile, so clonefile/fclonefileat return EOPNOTSUPP and
# copyfile's clone path falls back (Docs/compat/B3.md, C4.md).
CLONE_FIELDS = {"rc", "errno", "content", "mode", "type"}

VARIANT_FIELDS = {
    "C12 clonefile file": CLONE_FIELDS,
    "C12 clonefile exists": CLONE_FIELDS,
    "C12 clonefile missing": CLONE_FIELDS,
    "C12 clonefile dir": CLONE_FIELDS,
    "C12 clonefile symlink": CLONE_FIELDS,
    "C12 clonefile nofollow": CLONE_FIELDS,
    "C12 fclonefileat fd": CLONE_FIELDS,
    "C12 fclonefileat dotdot": CLONE_FIELDS,
    "C12 fclonefileat pipe": CLONE_FIELDS,
    "C12 copyfile clone": CLONE_FIELDS,
    "C12 copyfile cloneforce": CLONE_FIELDS,
    "C12 getattrlist vol": {"fstypename"},
    "C12 statfs base": {"fstypename", "bsize", "iosize"},
    "C12 statfs root": {"fstypename", "mnton"},
    "C12 proc_pidpath self": {"rc"},
    "C12 proc_pidpath child": {"rc"},
}

KNOWN_FIELDS = {
}

REQUIRED = [
    "C12PARITY-BEGIN",
    "C12PARITY-END",
]

TOKEN = re.compile(r"(\w+)=(\S+)")
ANSI = re.compile(r"\x1b\[[0-9;?]*[a-zA-Z]|\x1b[()][A-Z0-9]|\r")


def keyed(path):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        line = ANSI.sub("", line).strip()
        if "C12PARITY-" in line:
            line = line[line.index("C12PARITY-"):].split()[0]
            out.append((line, line))
            continue
        i = line.find("C12 ")
        if i < 0:
            continue
        line = line[i:].strip()
        m = re.match(r"^(.*?)(?:\s+\w+=\S+)+$", line)
        key = m.group(1) if m else line
        out.append((key, line))
    return out


def toks(line):
    return dict(TOKEN.findall(line))


def norm(k, v):
    # fdt letters are fd types: inherited stdio differs between the host run
    # (log file / pipe) and the guest serial console, so compare the open set.
    if k == "fdt" and v is not None:
        return "".join("-" if ch == "-" else "o" for ch in v)
    return v


def main():
    host = keyed(sys.argv[1])
    guest_lines = [l for _, l in keyed(sys.argv[2])]
    guest = {k: l for k, l in keyed(sys.argv[2])}
    rc = 0
    seen = set()
    for key, hline in host:
        seen.add(key)
        if key not in guest:
            print("MISSING guest: %s" % key)
            rc = 1
            continue
        gline = guest[key]
        if gline == hline:
            print("MATCH   %s" % key)
            continue
        ht, gt = toks(hline), toks(gline)
        diff = {k: (ht.get(k), gt.get(k)) for k in set(ht) | set(gt)
                if norm(k, ht.get(k)) != norm(k, gt.get(k))}
        if not diff:
            print("MATCH   %s (fd types normalized)" % key)
            continue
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
        if key not in seen:
            print("EXTRA guest: %s" % key)
            rc = 1
    for marker in REQUIRED:
        if marker not in guest_lines or marker not in [l for _, l in host]:
            print("MISSING marker %s" % marker)
            rc = 1
    print("C12-CLASSIFY:", "PASS" if rc == 0 else "FAIL")
    return rc


if __name__ == "__main__":
    sys.exit(main())
