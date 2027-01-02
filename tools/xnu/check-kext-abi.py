#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
"""Compare the type layouts of the kernel and the kexts built against it.

Usage: check-kext-abi.py <kernel dSYM DWARF or object> <kext object dir> <arch>

Every named struct, class and union that both the kernel's and a kext's DWARF
define must have the same size, the same offset for each member both declare
and the same vtable slot for each virtual method. The function tables that
the kernel and the kexts exchange must also be present on both sides.
"""
import os
import re
import subprocess
import sys

# Tables that must be compared: a run that does not see them proves nothing.
REQUIRED = (
    "crypto_functions", "pthread_functions_s", "pthread_callbacks_s",
    "kmod_info", "ccdigest_info", "ccmode_ecb", "ccmode_cbc", "ccmode_ctr",
    "ccmode_gcm", "ccmode_xts", "cckprng_funcs", "vnode_attr", "vfs_fsentry",
    "vnodeopv_desc", "IOService",
)

# Types whose sizes may differ, with the reason. Offsets of the members both
# sides declare are still compared.
SHORTER_VIEW = {
    # Opaque in the public headers; kexts neither allocate nor subclass them.
    "IOMemoryMap", "IOPMrootDomain",
    # corecrypto kext headers declare a prefix of these; the kernel reads
    # none of the members after it (impl, roundkey, compress_parallel).
    "ccdigest_info", "ccmode_ecb", "ccmode_xts",
    # The kernel holds only a pointer to the kext's generator context.
    "cckprng_ctx",
    # event_data[1] here, a flexible array in the kernel.
    "kern_event_msg",
    # 56 bytes against 48 reserved, inside the much larger uthread uu_save
    # union, which has no other user while a thread waits in psynch.
    "ksyn_waitq_element",
}
# Names the two sides give to unrelated types.
UNRELATED = {
    # msdosfs has its own.
    "extent",
    # IOHIDFamily's IOReporter.h is an inline stub that calls nothing.
    "IOReporter", "IOHistogramReporter", "IOReportLegend",
    "IOHistogramSegmentConfig",
}
# FreeBSD names that a ported driver's compat layer declares for itself. The
# kext never passes these to the kernel.
PRIVATE = {
    "IONVMEFamily": {"cdevsw", "sbuf", "thread"},
    "IOUSBFamily": {"cv", "host", "mtx", "sysctl_req"},
    "IOVirtIOBlock": {"mtx", "sysctl_oid", "sysctl_oid_list", "sysctl_req"},
    "IOVirtIOFamily": {"mtx", "sbuf", "sysctl_oid", "sysctl_oid_list",
                       "sysctl_req"},
}

DIE = re.compile(r"^0x([0-9a-f]+): ( *)(DW_TAG_\w+|NULL)")
ATTR = re.compile(r"^\s+DW_AT_(\w+)\s+\((.*)\)\s*$")
TYPES = ("DW_TAG_structure_type", "DW_TAG_class_type", "DW_TAG_union_type")


def dies(path):
    """Yields (offset, depth, tag, attributes) for every DIE of the file."""
    p = subprocess.Popen(["dwarfdump", "--debug-info", path],
                         stdout=subprocess.PIPE, text=True, errors="replace")
    cur = None
    for line in p.stdout:
        if line.startswith("0x"):
            m = DIE.match(line)
            if m:
                if cur:
                    yield cur
                cur = None
                if m.group(3) != "NULL":
                    cur = (int(m.group(1), 16), len(m.group(2)) // 2,
                           m.group(3), {})
                continue
        if cur:
            m = ATTR.match(line)
            if m:
                cur[3][m.group(1)] = m.group(2)
    if cur:
        yield cur
    if p.wait():
        sys.exit("check-kext-abi: dwarfdump failed on " + path)


def text(value):
    return value.strip('"') if value else None


def number(value):
    m = re.search(r"0x[0-9a-f]+|\d+", value)
    return int(m.group(0), 0)


def layouts(path, out):
    """Adds the file's types to out: name -> set of (size, members, slots)."""
    stack = []          # (depth, scope name, record or None)
    anonymous = {}      # DIE offset -> record
    typedefs = []       # (name, referenced DIE offset)
    done = []           # (qualified name, record)
    for offset, depth, tag, at in dies(path):
        while stack and stack[-1][0] >= depth:
            stack.pop()
        parent = stack[-1] if stack else (0, "", None)
        name = text(at.get("name"))
        if tag == "DW_TAG_namespace":
            stack.append((depth, parent[1] + (name or "") + "::", None))
        elif tag in TYPES:
            record = None
            if "byte_size" in at and "declaration" not in at:
                record = (number(at["byte_size"]), {}, {})
                if name:
                    done.append((parent[1] + name, record))
                else:
                    anonymous[offset] = record
            stack.append((depth, parent[1] + (name or "(anon)") + "::", record))
        elif parent[2] is not None and tag == "DW_TAG_member":
            if name and "data_member_location" in at:
                bit = at.get("data_bit_offset")
                parent[2][1][name] = (number(at["data_member_location"]),
                                      number(bit) if bit else None)
        elif parent[2] is not None and tag == "DW_TAG_subprogram":
            if "vtable_elem_location" in at:
                # "DW_OP_constu 0x7" holds the slot.
                slot = number(at["vtable_elem_location"].split()[-1])
                key = text(at.get("linkage_name")) or name
                parent[2][2][key] = slot
        elif tag == "DW_TAG_typedef" and name and "type" in at:
            typedefs.append((parent[1] + name, number(at["type"])))
    done += [(n, anonymous[o]) for n, o in typedefs if o in anonymous]
    for name, record in done:
        if "(anon)" in name:
            continue
        known = out.setdefault(name, [])
        if record not in known:
            known.append(record)


def differences(kernel, kext, sizes):
    out = []
    if sizes and kernel[0] != kext[0]:
        out.append("size %d, kext %d" % (kernel[0], kext[0]))
    for what, i in (("offset of", 1), ("vtable slot of", 2)):
        for key in sorted(set(kernel[i]) & set(kext[i])):
            # Padding that stands for the kernel's private members.
            if key == "__reserved":
                continue
            if kernel[i][key] != kext[i][key]:
                out.append("%s %s %s, kext %s" %
                           (what, key, kernel[i][key], kext[i][key]))
    return out


def main():
    kernel_path, objdir, arch = sys.argv[1:4]
    kernel = {}
    layouts(kernel_path, kernel)
    objects = {}        # kext -> objects
    for root, _, files in os.walk(objdir):
        # The linked binaries hold no DWARF; the objects do.
        m = re.search(r"/Kernel/Extensions/([^/]+)", root)
        if m:
            objects.setdefault(m.group(1), []).extend(
                os.path.join(root, f) for f in files
                if f.endswith((".o", ".cpo")) and not f.startswith("."))
    failures = {}
    seen = set()
    for kext, paths in sorted(objects.items()):
        types = {}
        for path in paths:
            layouts(path, types)
        for name, records in types.items():
            if name not in kernel:
                continue
            seen.add(name)
            if name in UNRELATED or name in PRIVATE.get(kext, ()):
                continue
            for record in records:
                # A name can have several definitions in the kernel (one per
                # translation unit view); one of them has to match.
                found = [differences(k, record, name not in SHORTER_VIEW)
                         for k in kernel[name]]
                if all(found):
                    failures.setdefault(name, (min(found, key=len), set()))
                    failures[name][1].add(kext)
    for name, (found, kexts) in sorted(failures.items()):
        print("DIFF %s [%s]: %s" % (name, " ".join(sorted(kexts)),
                                   "; ".join(found[:4])))
    missing = [n for n in REQUIRED if n not in seen]
    if missing:
        print("check-kext-abi: not compared: " + " ".join(missing))
    print("check-kext-abi %s: %d types compared, %d differ, %d required "
          "missing" % (arch, len(seen), len(failures), len(missing)))
    return 1 if failures or missing or not seen else 0


if __name__ == "__main__":
    sys.exit(main())
