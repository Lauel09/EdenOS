#!/usr/bin/env python3
"""C5 per-check classifier: host references vs guest outputs (one file per probe).

Usage: C5-parity-classify.py GUEST_DIR
Guest files are C5-<probe>.txt; host references are tools/tests/C5-<probe>.host.txt.
Exit 0 only when every difference is an enumerated VARIANT or KNOWN version-line diff.
"""
import os
import sys

PROBES = ["signals", "pthread", "kqueue", "process", "pipe-pty", "mmap", "limits"]

VARIANT_PREFIXES = [
    "C5LIM rlimit stack ",
    "C5LIM rlimit nofile ",
    "C5LIM rlimit nproc ",
    "C5LIM sysconf open_max ",
    "C5LIM sysconf child_max ",
    "C5LIM sysconf nproc_onln ",
    "C5LIM sysconf nproc_conf ",
    "C5LIM sysconf phys_pages ",
    "C5PTY pipe-fill capacity=",
]

KNOWN = {
    "C5LIM setrlimit-infinity ": "C5LIM setrlimit-infinity rc=-1 errno=22 took=0",
    "C5LIM sysconf arg_max ": "C5LIM sysconf arg_max v=262144 errno=0",
}


def key(line):
    return line.split("=")[0]


def classify(host_lines, guest_lines):
    host = {}
    guest = {}
    order = []
    for line in host_lines:
        k = key(line)
        if k not in host:
            order.append(k)
        host[k] = line
    for line in guest_lines:
        guest[key(line)] = line
    results = []
    diffs = 0
    for k in order:
        h = host[k]
        g = guest.pop(k, "<missing>")
        if h == g:
            results.append(("MATCH", h))
            continue
        if any(h.startswith(p) for p in VARIANT_PREFIXES):
            results.append(("VARIANT", "%s | guest: %s" % (h, g)))
            continue
        known = None
        for p, expected in KNOWN.items():
            if h.startswith(p):
                known = expected
        if known is not None and g == known:
            results.append(("KNOWN", "%s | guest: %s" % (h, g)))
            continue
        diffs += 1
        results.append(("DIFF", "%s | guest: %s" % (h, g)))
    for k, g in guest.items():
        diffs += 1
        results.append(("EXTRA", "guest: %s" % g))
    return results, diffs


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    guest_dir = sys.argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    total_diffs = 0
    for p in PROBES:
        host_path = os.path.join(here, "C5-%s.host.txt" % p)
        guest_path = os.path.join(guest_dir, "C5-%s.txt" % p)
        if not os.path.exists(guest_path):
            print("%s: MISSING guest output %s" % (p, guest_path))
            total_diffs += 1
            continue
        with open(host_path) as f:
            host_lines = f.read().splitlines()
        with open(guest_path) as f:
            guest_lines = f.read().splitlines()
        results, diffs = classify(host_lines, guest_lines)
        total_diffs += diffs
        counts = {}
        for kind, _ in results:
            counts[kind] = counts.get(kind, 0) + 1
        print("%s: %s" % (p, " ".join("%s=%d" % kv for kv in sorted(counts.items()))))
        for kind, line in results:
            if kind in ("DIFF", "VARIANT", "KNOWN", "EXTRA"):
                print("  %s %s" % (kind, line))
    print("C5 classify: %s" % ("PASS" if total_diffs == 0 else "FAIL diffs=%d" % total_diffs))
    return 0 if total_diffs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
