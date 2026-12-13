#!/usr/bin/env python3
"""C8-vm per-check classifier: host vs guest output.

No KNOWN rules remain (C16): the guest user VA limit now matches the
macOS 26 host (MACH_VM_MAX_ADDRESS 0x7FFFFE000000, commpage nesting
block 0xFC0000000/1GiB reserved per task). Any DIFF is a failure.
"""
import sys

KNOWN = ()


def key(line):
    for k in KNOWN:
        if line.startswith("C8VM " + k + " "):
            return k
    return None


def main(host_path, guest_path):
    host = [l.rstrip("\n") for l in open(host_path) if l.strip()]
    guest = [l.rstrip("\n") for l in open(guest_path) if l.strip()]
    rc = 0
    if len(host) != len(guest):
        print("LINES host=%d guest=%d" % (len(host), len(guest)))
        rc = 1
    for i in range(min(len(host), len(guest))):
        h, g = host[i], guest[i]
        if h == g:
            print("%3d MATCH %s" % (i + 1, h))
        elif key(h) is not None and key(g) is not None and key(h) == key(g):
            print("%3d KNOWN %s | host %s | guest %s" % (i + 1, key(h), h, g))
        else:
            print("%3d DIFF host=%r guest=%r" % (i + 1, h, g))
            rc = 1
    print("C8-VM-CLASSIFY:", "PASS" if rc == 0 else "FAIL")
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
