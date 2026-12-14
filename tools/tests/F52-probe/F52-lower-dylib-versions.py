#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Lower every LC_LOAD_DYLIB current/compatibility version to 0 so the binary
# loads against any EdenOS framework version (the recorded numbers come from
# the macOS SDK used for the arm64 cross-build).
import struct
import sys

DYLIB_CMDS = {0xC, 0x80000018, 0x8000001F, 0x20, 0x80000023}


def patch(path, out):
    data = bytearray(open(path, 'rb').read())
    magic = struct.unpack_from('<I', data, 0)[0]
    if magic != 0xFEEDFACF:
        raise SystemExit('not a 64-bit Mach-O: %s' % path)
    ncmds = struct.unpack_from('<I', data, 16)[0]
    off = 32
    changed = 0
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from('<II', data, off)
        if cmd in DYLIB_CMDS:
            struct.pack_into('<II', data, off + 16, 0, 0)
            changed += 1
        off += cmdsize
    open(out, 'wb').write(data)
    print('patched %d dylib commands in %s' % (changed, out))


if __name__ == '__main__':
    patch(sys.argv[1], sys.argv[2])
