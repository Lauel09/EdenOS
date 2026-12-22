#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""C32: compare the host golden C32-probe lines with a guest run.

Usage: C32-compare.py <host-golden> <guest-output-or-serial-log>
Exit 0 when every difference is an enumerated VARIANT, 1 on a hard diff.
"""
import re
import sys

VARIANTS = {
    # guest vm_remap() returns -304 (kernel id-3814 MIG request check) while
    # mach_vm_remap() works, so libobjc block trampolines cannot be allocated.
    # Tracked as a kernel bug; remove these entries when it is fixed.
    "TRAMP-AVAIL": "guest vm_remap=-304, imp_implementationWithBlock unavailable",
    "SWIZ-SETIMP": "guest vm_remap=-304, block trampolines unavailable",
    "SWIZ-REPLACE": "guest vm_remap=-304, block trampolines unavailable",
    "SWIZ-REPLACE-PREV": "guest vm_remap=-304, block trampolines unavailable",
    # The guest Foundation creates no tagged objects (it never references
    # _objc_registerTaggedPointerClass), so only the runtime's own tagged
    # classes are exercised (TAGC-*), not Foundation's NSNumber/NSString/NSDate.
    "TAG-NUM-TAGGED": "guest Foundation has no tagged pointer classes",
    "TAG-STR-TAGGED": "guest Foundation has no tagged pointer classes",
    "TAG-DATE-TAGGED": "guest Foundation has no tagged pointer classes",
}

LINE = re.compile(r"^C32-([A-Z0-9-]+)=(.*)$")


def parse(path):
    vals = {}
    order = []
    with open(path, "rb") as f:
        for raw in f.read().decode("utf-8", "replace").splitlines():
            raw = raw.rstrip("\r")
            m = LINE.match(raw)
            if not m:
                continue
            k = m.group(1)
            if k not in vals:
                order.append(k)
            vals[k] = m.group(2)
    return order, vals


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    horder, host = parse(sys.argv[1])
    gorder, guest = parse(sys.argv[2])
    hard, variant, missing = [], [], []
    for k in horder:
        if k not in guest:
            missing.append(k)
            continue
        if host[k] == guest[k]:
            continue
        if k in VARIANTS:
            variant.append((k, host[k], guest[k], VARIANTS[k]))
        else:
            hard.append((k, host[k], guest[k]))
    extra = [k for k in gorder if k not in host]
    for k, h, g, why in variant:
        print(f"VARIANT C32-{k} host={h} guest={g} ({why})")
    for k, h, g in hard:
        print(f"HARD    C32-{k} host={h} guest={g}")
    for k in missing:
        print(f"MISSING C32-{k} host={host[k]}")
    for k in extra:
        print(f"EXTRA   C32-{k} guest={guest[k]}")
    print(f"C32-COMPARE hard-diffs={len(hard)} variants={len(variant)} "
          f"missing={len(missing)} extra={len(extra)} "
          f"hostlines={len(horder)} guestlines={len(gorder)}")
    return 0 if not hard and not missing else 1


if __name__ == "__main__":
    sys.exit(main())
