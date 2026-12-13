#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import struct, sys, os

MH_MAGIC_64 = 0xfeedfacf
LC_SEGMENT_64 = 0x19
LC_SYMTAB = 0x2
LC_LOAD_DYLIB = 0xc
LC_MAIN = 0x80000028
LC_SOURCE_VERSION = 0x2a
LC_BUILD_VERSION = 0x32
LC_DYLD_INFO_ONLY = 0x80000022
LC_DYLD_CHAINED_FIXUPS = 0x80000034
LC_CODE_SIGNATURE = 0x1d

def u32(b, o): return struct.unpack_from('<I', b, o)[0]
def p32(b, o, v): struct.pack_into('<I', b, o, v)
def p64(b, o, v): struct.pack_into('<Q', b, o, v)

def commands(b):
    ncmds = u32(b, 16)
    off = 32
    out = []
    for i in range(ncmds):
        cmd = u32(b, off)
        size = u32(b, off + 4)
        out.append((i, cmd, size, off))
        if size == 0:
            break
        off += size
    return out

def find(b, cmd):
    for c in commands(b):
        if c[1] == cmd:
            return c
    return None

def seg_by_name(b, name):
    for (i, cmd, size, off) in commands(b):
        if cmd != LC_SEGMENT_64:
            continue
        if bytes(b[off + 8:off + 24]).split(b'\0')[0] == name:
            return (i, cmd, size, off)
    return None

def segments(b):
    out = []
    for (i, cmd, size, off) in commands(b):
        if cmd != LC_SEGMENT_64:
            continue
        out.append(dict(
            name=bytes(b[off + 8:off + 24]).split(b'\0')[0],
            vmaddr=struct.unpack_from('<Q', b, off + 24)[0],
            fileoff=struct.unpack_from('<Q', b, off + 40)[0],
            filesize=struct.unpack_from('<Q', b, off + 48)[0]))
    return out

def fixups_off(b):
    c = find(b, LC_DYLD_CHAINED_FIXUPS)
    return u32(b, c[3] + 8)

def chain_entries(b):
    fo = fixups_off(b)
    starts = fo + u32(b, fo + 4)
    seg_count = u32(b, starts)
    segs = segments(b)
    ents = []
    for i in range(seg_count):
        so = u32(b, starts + 4 + 4 * i)
        if not so:
            continue
        si = starts + so
        page_size, pf = struct.unpack_from('<HH', b, si + 4)
        page_count = struct.unpack_from('<H', b, si + 20)[0]
        seg = segs[i]
        for p in range(page_count):
            ps = struct.unpack_from('<H', b, si + 22 + 2 * p)[0]
            if ps in (0xFFFF, 0x8000) or ps & 0x8000:
                continue
            off = ps
            while True:
                foff = seg['fileoff'] + p * page_size + off
                val = struct.unpack_from('<Q', b, foff)[0]
                ents.append([foff, val, pf, p])
                if pf == 1:
                    nxt = (val >> 51) & 0x7FF
                    step = 8
                else:
                    nxt = (val >> 51) & 0xFFF
                    step = 4
                if nxt == 0:
                    break
                off += nxt * step
    return ents

def image_base(b):
    t = seg_by_name(b, b'__TEXT')
    return struct.unpack_from('<Q', b, t[3] + 24)[0]

def set_pointer_format(b, fmt):
    fo = fixups_off(b)
    starts = fo + u32(b, fo + 4)
    seg_count = u32(b, starts)
    for i in range(seg_count):
        so = u32(b, starts + 4 + 4 * i)
        if so:
            struct.pack_into('<H', b, starts + so + 6, fmt)


def variant(name, base):
    def reg(fn):
        variants.append((name, base, fn))
        return fn
    return reg

variants = []

@variant('ok-chained', 'base-chained')
def _(b): pass

@variant('cmdsize-zero', 'base-chained')
def _(b):
    s = seg_by_name(b, b'__TEXT'); p32(b, s[3] + 4, 0)

@variant('cmdsize-odd', 'base-chained')
def _(b):
    m = find(b, LC_MAIN); p32(b, m[3] + 4, 25)

@variant('sizeofcmds-huge', 'base-chained')
def _(b):
    p32(b, 20, 0x100000)

@variant('sizeofcmds-past-file', 'base-chained')
def _(b):
    p32(b, 20, len(b) - 32)

@variant('text-fileoff-past-eof', 'base-chained')
def _(b):
    s = seg_by_name(b, b'__TEXT'); p64(b, s[3] + 40, len(b))

@variant('data-vmaddr-overlap', 'base-chained')
def _(b):
    t = seg_by_name(b, b'__TEXT'); d = seg_by_name(b, b'__DATA_CONST')
    p64(b, d[3] + 24, struct.unpack_from('<Q', b, t[3] + 24)[0])

@variant('no-entry', 'base-chained')
def _(b):
    m = find(b, LC_MAIN); p32(b, m[3], LC_SOURCE_VERSION)

@variant('main-entryoff-bad', 'base-chained')
def _(b):
    m = find(b, LC_MAIN); p64(b, m[3] + 8, len(b))

@variant('dylib-name-off', 'base-chained')
def _(b):
    d = find(b, LC_LOAD_DYLIB); p32(b, d[3] + 8, 0x1000)

@variant('dylib-cmdsize-small', 'base-chained')
def _(b):
    d = find(b, LC_LOAD_DYLIB); p32(b, d[3] + 4, 8)

@variant('build-version-ios', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 8, 2)

@variant('build-version-unknown', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 8, 99)

@variant('build-version-zero', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 8, 0)

@variant('build-version-iosmac', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 8, 6)

@variant('build-version-visionos', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 8, 11)

@variant('build-version-minos99', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 12, 99 << 16)

@variant('build-version-sdk99', 'base-chained')
def _(b):
    c = find(b, LC_BUILD_VERSION); p32(b, c[3] + 16, 99 << 16)

@variant('chained-format-invalid', 'base-chained')
def _(b):
    set_pointer_format(b, 0)

@variant('chained-format-arm64e', 'base-chained')
def _(b):
    # relabel the chain pointer format only; payload stays 64
    set_pointer_format(b, 1)

@variant('chained-64-offset', 'base-chained')
def _(b):
    base = image_base(b)
    ents = chain_entries(b)
    for foff, val, pf, _pg in ents:
        if pf != 2 or (val >> 63):
            continue
        target = (val & 0xFFFFFFFFF) | (((val >> 36) & 0xFF) << 56)
        nt = target - base
        nv = (val & ~((1 << 36) - 1) & ~(0xFF << 36)) | nt
        struct.pack_into('<Q', b, foff, nv)
    set_pointer_format(b, 6)

@variant('chained-arm64e', 'base-chained')
def _(b):
    ents = chain_entries(b)
    new = []
    for foff, val, pf, pg in ents:
        assert pf == 2 and foff % 8 == 0
        if val >> 63:
            ordinal = val & 0xFFFFFF
            addend = (val >> 24) & 0xFF
            if addend & 0x80:
                addend -= 0x100
            assert ordinal < 0x10000 and -(1 << 18) <= addend < (1 << 18)
            new.append((foff, (ordinal & 0xFFFF) | ((addend & 0x7FFFF) << 32) | (1 << 63), 0, pg))
        else:
            target = (val & 0xFFFFFFFFF) | (((val >> 36) & 0xFF) << 56)
            assert target < (1 << 43)
            new.append((foff, target, 0, pg))
    # next fields in 8-byte units
    for i, (foff, val, _, pg) in enumerate(new):
        nxt_bytes = (new[i + 1][0] - foff) if i + 1 < len(new) and new[i + 1][3] == pg else 0
        assert nxt_bytes % 8 == 0 and nxt_bytes // 8 < 0x800
        struct.pack_into('<Q', b, foff, val | ((nxt_bytes // 8) << 51))
    set_pointer_format(b, 1)

@variant('chained-bind-ordinal-bad', 'base-chained')
def _(b):
    for foff, val, pf, _pg in chain_entries(b):
        if pf == 2 and (val >> 63):
            struct.pack_into('<Q', b, foff, (val & ~0xFFFFFF) | 0xFFFFF0)
            break


@variant('symtab-stroff-past-eof', 'base-chained')
def _(b):
    s = find(b, LC_SYMTAB); p32(b, s[3] + 16, len(b) + 0x1000)

@variant('codesig-dataoff-past-eof', 'base-chained')
def _(b):
    s = find(b, LC_CODE_SIGNATURE); p32(b, s[3] + 8, len(b) + 0x1000)

@variant('dup-main', 'base-chained')
def _(b):
    s = find(b, LC_SOURCE_VERSION); p32(b, s[3], LC_MAIN)

@variant('ok-classic', 'base-classic')
def _(b): pass

@variant('dyldinfo-rebase-past-eof', 'base-classic')
def _(b):
    c = find(b, LC_DYLD_INFO_ONLY); p32(b, c[3] + 8, len(b) + 0x1000)

@variant('dyldinfo-export-past-eof', 'base-classic')
def _(b):
    c = find(b, LC_DYLD_INFO_ONLY); p32(b, c[3] + 40, len(b) + 0x1000)

def main():
    indir, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    bases = {}
    for base in ('base-chained', 'base-classic'):
        with open(os.path.join(indir, base), 'rb') as f:
            bases[base] = f.read()
    for name, base, fn in variants:
        b = bytearray(bases[base])
        fn(b)
        dst = os.path.join(outdir, 'C37-' + name)
        with open(dst, 'wb') as f:
            f.write(b)
        os.chmod(dst, 0o755)
    print('mutate: %d variants' % len(variants))

if __name__ == '__main__':
    main()
