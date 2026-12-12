#!/usr/bin/env python3
"""C11-sysctl per-check classifier: host vs guest output.

Usage: C11-sysctl-classify.py HOST.txt GUEST.txt

Prints MATCH / DIFF / VARIANT / KNOWN per check and exits 0 only when every
non-variant check matches and every variant field passes its format check
(see Docs/compat/C11.md).  VARIANT = machine-specific value that legitimately
differs between this Mac and a QEMU guest; the format rules below keep it
typed (positive, power of two, non-empty, arch-consistent) instead of
hardcoding the host value.
"""
import re
import sys

# key -> fields allowed to differ, each mapped to a format validator name
VARIANT = {
    "C11 sysctl hw.model": {"value": "nonempty"},
    "C11 sysctl hw.ncpu": {"value": "positive"},
    "C11 sysctl hw.physicalcpu": {"value": "positive"},
    "C11 sysctl hw.logicalcpu": {"value": "positive"},
    "C11 sysctl hw.physicalcpu_max": {"value": "positive"},
    "C11 sysctl hw.logicalcpu_max": {"value": "positive"},
    "C11 sysctl hw.cputype": {"value": "cputype"},
    "C11 sysctl hw.cpusubtype": {"value": "nonneg"},
    "C11 sysctl hw.cpufamily": {"value": "nonneg"},
    "C11 sysctl hw.memsize": {"value": "positive"},
    "C11 sysctl hw.tbfrequency": {"value": "positive"},
    "C11 sysctl vm.pagesize": {"value": "pagesize"},
    "C11 sysctl machdep.cpu.brand_string": {"value": "nonempty"},
    "C11 sysctl kern.version": {"value": "kernelversion"},
    "C11 uname": {"nodename": "nonempty"},
}
REQUIRED = ["C11SYS-BEGIN", "C11SYS-END"]
TOKEN = re.compile(r"(\w+)=(\S+)")


def keyed(path):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if not line:
            continue
        m = re.match(r"^(C11 sysctl \S+|C11 [a-zA-Z][\w.-]*(?: [\w.-]+)?)(?= )",
                     line)
        out.append((m.group(1) if m else line, line))
    return out


def toks(line):
    return dict(TOKEN.findall(line))


def fmt_ok(kind, value, ctx):
    if kind == "nonempty":
        return bool(value)
    if kind == "positive":
        return value is not None and value.isdigit() and int(value) > 0
    if kind == "nonneg":
        return value is not None and value.isdigit()
    if kind == "pagesize":
        return value is not None and value.isdigit() and int(value) in (4096, 16384)
    if kind == "cputype":
        if ctx.get("machine") == "arm64":
            return value == ctx.get("arm64_const")
        return value is not None and value.isdigit() and int(value) > 0
    if kind == "kernelversion":
        return value is not None and value.startswith("Darwin Kernel Version ")
    return False


def main():
    host = keyed(sys.argv[1])
    guest_pairs = keyed(sys.argv[2])
    guest = {k: l for k, l in guest_pairs}
    guest_lines = [l for _, l in guest_pairs]
    ctx = {}
    for _, line in host:
        t = toks(line)
        if "machine" in t:
            ctx["machine"] = t["machine"]
        if "arm64_const" in t:
            ctx["arm64_const"] = t["arm64_const"]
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
                if ht.get(k) != gt.get(k)}
        allowed = VARIANT.get(key, {})
        bad = {}
        for k, v in diff.items():
            if k == "len" and key in VARIANT:
                continue
            elif k not in allowed or not fmt_ok(allowed[k], v[1], ctx):
                bad[k] = v
        if not bad:
            print("VARIANT %s %s" % (key, diff))
        else:
            print("DIFF    %s %s" % (key, bad))
            rc = 1
    for key, _ in guest_pairs:
        if key not in seen:
            print("EXTRA guest: %s" % key)
            rc = 1
    for marker in REQUIRED:
        if marker not in guest_lines:
            print("MISSING marker %s" % marker)
            rc = 1
    print("C11-CLASSIFY:", "PASS" if rc == 0 else "FAIL")
    return rc


if __name__ == "__main__":
    sys.exit(main())
