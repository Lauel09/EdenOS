#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Build malformed Mach-O variants of a good dylib for the C51 corpus.
import os
import struct
import sys


def loadcmds(d):
    ncmds = struct.unpack_from('<I', d, 16)[0]
    off = 32
    cmds = []
    for _ in range(ncmds):
        cmd, cs = struct.unpack_from('<II', d, off)
        cmds.append((cmd, cs, off))
        off += cs
    return cmds


def find(d, cmdwant):
    for cmd, cs, off in loadcmds(d):
        if cmd == cmdwant:
            return off
    return None


def variants(orig):
    v = {}
    d = bytearray(orig)
    struct.pack_into('<I', d, 0, 0xdeadbeef)
    v['bad-magic'] = d
    d = bytearray(orig)
    struct.pack_into('<I', d, 16, 0xffff)
    v['bad-ncmds'] = d
    d = bytearray(orig)
    struct.pack_into('<I', d, 20, 0xffff)
    v['bad-sizeofcmds'] = d
    d = bytearray(orig)
    struct.pack_into('<I', d, 32 + 4, 0)
    v['bad-cmdsize-zero'] = d
    d = bytearray(orig)
    struct.pack_into('<I', d, 32 + 4, 0xffff)
    v['bad-cmdsize-huge'] = d
    v['truncated'] = bytearray(orig[:len(orig) // 2])
    off = find(orig, 0x80000034)
    if off is not None:
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 8, len(orig) + 0x1000)
        v['chained-dataoff-bad'] = d
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 12, 0xfffffff)
        v['chained-datasize-bad'] = d
        dataoff = struct.unpack_from('<I', orig, off + 8)[0]
        starts = struct.unpack_from('<I', orig, dataoff + 4)[0]
        sb = dataoff + starts
        d = bytearray(orig)
        struct.pack_into('<I', d, dataoff + 4, 0xfffffff)
        v['chained-starts-bad'] = d
        seg_count = struct.unpack_from('<I', orig, sb)[0]
        for s in range(seg_count):
            so = struct.unpack_from('<I', orig, sb + 4 + 4 * s)[0]
            if so:
                d = bytearray(orig)
                struct.pack_into('<I', d, sb + 4 + 4 * s, 0xfffffff)
                v['chained-segoff-bad'] = d
                break
        d = bytearray(orig)
        struct.pack_into('<I', d, off, 0x7ffffffe)
        v['chained-cmd-gone'] = d
    off = find(orig, 0x32)
    if off is not None:
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 12, 99 << 16)
        v['minos-99'] = d
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 8, 2)
        v['platform-ios'] = d
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 8, 0)
        v['platform-zero'] = d
    d = bytearray(orig)
    for cmd, cs, off in loadcmds(orig):
        if cmd == 0x19:
            struct.pack_into('<Q', d, off + 40, len(orig) + 0x100000)
            v['segment-fileoff-bad'] = d
            break
    off = find(orig, 0xc)
    if off is not None:
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 8, 0xffff)
        v['dylib-name-bad'] = d
    off = find(orig, 0x1d)
    if off is not None:
        d = bytearray(orig)
        struct.pack_into('<I', d, off + 8, len(orig) + 0x1000)
        v['codesig-dataoff-bad'] = d
        d = bytearray(orig)
        struct.pack_into('<I', d, off, 0x7fffffff)
        v['codesig-cmd-gone'] = d
    return v


def main():
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    orig = open(src, 'rb').read()
    for name, data in variants(orig).items():
        open(os.path.join(outdir, name + '.dylib'), 'wb').write(bytes(data))
    print("C51-mkcorpus: wrote variants of %s to %s" % (os.path.basename(src), outdir))


if __name__ == '__main__':
    main()
