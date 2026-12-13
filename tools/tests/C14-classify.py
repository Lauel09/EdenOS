#!/usr/bin/env python3
"""C14 parity classifier: compare host and guest probe output per check.

Usage: C14-classify.py HOST.txt GUEST.txt

Prints MATCH/VARIANT/DIFF per check name. Exit 0 only when no DIFF and the
DONE marker reports fails=0 on both sides.
"""
import re
import sys

# Fields allowed to differ (documented machine differences; see Docs/compat/C14.md).
VARIANT_FIELDS = {}

TOKEN = re.compile(r"(\w+)=(\S+)")


def parse(path):
    checks = {}
    done = None
    begin = False
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if line == "C14-BEGIN":
            begin = True
            continue
        if line.startswith("C14-DONE"):
            done = line
            continue
        if not line.startswith("C14 "):
            continue
        rest = line[4:]
        name, _, tail = rest.partition(" ")
        checks[name] = dict(TOKEN.findall(tail))
    return begin, checks, done


def main():
    if len(sys.argv) != 3:
        print("usage: C14-classify.py HOST.txt GUEST.txt", file=sys.stderr)
        return 2
    hb, host, hdone = parse(sys.argv[1])
    gb, guest, gdone = parse(sys.argv[2])
    diffs = 0
    if not (hb and gb):
        print("DIFF missing C14-BEGIN marker host=%d guest=%d" % (hb, gb))
        diffs += 1
    for name in host:
        if name not in guest:
            print("DIFF %s missing in guest" % name)
            diffs += 1
            continue
        h, g = host[name], guest[name]
        variant = VARIANT_FIELDS.get(name, set())
        bad = []
        for k in h:
            if k in variant:
                continue
            if k not in g or g[k] != h[k]:
                bad.append("%s host=%s guest=%s" % (k, h[k], g.get(k, "<missing>")))
        for k in g:
            if k not in h and k not in variant:
                bad.append("%s host=<missing> guest=%s" % (k, g[k]))
        if bad:
            print("DIFF %s %s" % (name, "; ".join(bad)))
            diffs += 1
        else:
            print("MATCH %s" % name)
    for name in guest:
        if name not in host:
            print("DIFF %s extra in guest" % name)
            diffs += 1
    for label, done in (("host", hdone), ("guest", gdone)):
        if done is None:
            print("DIFF %s missing C14-DONE" % label)
            diffs += 1
        elif "fails=0" not in done:
            print("DIFF %s %s" % (label, done))
            diffs += 1
    print("C14-CLASSIFY: %s" % ("PASS" if diffs == 0 else "FAIL"))
    return 0 if diffs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
