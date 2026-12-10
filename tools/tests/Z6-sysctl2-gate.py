#!/usr/bin/env python3
"""Z6 sysctl2 gate: compare hw.optional/vm.* host vs guest.

Usage: Z6-sysctl2-gate.py <serial.log> <host-sysctl2.txt>

x86-only hw.optional.* names that exist on the x86_64 guest but not the arm64
host are recorded as arch-INFO (not a parity failure).  All other name/type/
size-class differences are failures.  Apple: xnu kern_mib.c, vm_unix.c.
"""
import sys

X86_ONLY = {
    "hw.optional.aes", "hw.optional.avx1_0", "hw.optional.avx2_0",
    "hw.optional.fma", "hw.optional.mmx", "hw.optional.sse",
    "hw.optional.sse2", "hw.optional.sse3", "hw.optional.sse4_1",
    "hw.optional.sse4_2", "hw.optional.x86_64",
}


def parse(path):
    data = open(path, "rb").read().decode("utf-8", "replace").replace("\r", "")
    if "Z6-SYSCTL2-BEGIN" in data:
        data = data.split("Z6-SYSCTL2-BEGIN")[1].split("Z6-SYSCTL2-END")[0]
    out = {}
    for line in data.splitlines():
        if not line.startswith("name="):
            continue
        fields = dict(x.split("=", 1) for x in line.split() if "=" in x)
        out[fields["name"]] = (fields.get("exist"), fields.get("type"),
                               fields.get("sizeclass"))
    return out


def main():
    guest = parse(sys.argv[1])
    host = parse(sys.argv[2])
    info = []
    bad = []
    for name in sorted(set(host) | set(guest)):
        h = host.get(name, ("0", "-", "-"))
        g = guest.get(name, ("0", "-", "-"))
        if h == g:
            continue
        if name in X86_ONLY and g[0] == "1" and h[0] == "0":
            info.append(name)
            continue
        bad.append("%s host=%s guest=%s" % (name, h, g))
    for name in info:
        print("INFO arch-only: %s" % name)
    if bad:
        for b in bad:
            print("FAIL %s" % b)
        print("Z6-SYSCTL2-GATE FAIL")
        return 1
    print("Z6-SYSCTL2-GATE PASS (%d compared, %d arch-INFO)" %
          (len(set(host) | set(guest)), len(info)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
