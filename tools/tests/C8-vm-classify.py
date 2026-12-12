#!/usr/bin/env python3
"""C8-vm per-check classifier: host vs guest output.

KNOWN (enumerated, not a failure): fixed_high/fixed_top fixed-address
allocations above the guest user VA limit. Guest MACH_VM_MAX_ADDRESS is
0xFC0000000 (63 GiB, osfmk/mach/arm/vm_param.h:159) while the macOS 26 host
accepts up to 0x7FFFFE000000; the comm page at 0xFFFFFC000 sits just above
the guest limit (osfmk/arm/cpu_capabilities.h:117) so raising it needs the
pmap shared-page nesting reworked (osfmk/arm/pmap.c:11928).
"""
import sys

KNOWN = ("fixed_high", "fixed_top")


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
