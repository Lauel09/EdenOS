#!/usr/bin/env python3
"""Unit tests for tools/image/kcgen.py (arm64 kernelcache builder).

Synthetic Mach-O kext bundles + a fake kernel with the reserved
__PRELINK_*/__PLK_* segments are generated with the stdlib only, so the
tests run on macOS and Linux with no toolchain.  They pin the reloc
semantics kcgen must match: UNSIGNED adds the target, PAGE21/PAGEOFF12
use the architectural 4K ADRP page (not the 16K kernel page), scaled
PAGEOFF12 shifts by r_length while ADD-immediate does not, BRANCH26 is
pc-relative, POINTER_TO_GOT writes the GOT slot VA, and check mode can
resolve kernel-export names through synthetic VAs.

Run: python3 tools/tests/test_kcgen.py
"""
import os
import plistlib
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "image"))
import kcgen  # noqa: E402

PAGE = 0x4000
KTEXT = kcgen.DEFAULT_KERNEL_TEXT_VA
PRELINK = kcgen.DEFAULT_PRELINK_TEXT_VA
KMOD_SIZE = 200


def _cmd_seg(buf, off, name, vmaddr, vmsize, fileoff, filesize, sections):
    struct.pack_into("<II", buf, off, kcgen.LC_SEGMENT_64,
                     72 + 80 * len(sections))
    buf[off + 8:off + 24] = name.encode().ljust(16, b"\0")[:16]
    struct.pack_into("<QQQQIIII", buf, off + 24, vmaddr, vmsize, fileoff,
                     filesize, 7, 5, len(sections), 0)
    for i, (sname, saddr, ssize, soff, sflags) in enumerate(sections):
        so = off + 72 + 80 * i
        buf[so:so + 16] = sname.encode().ljust(16, b"\0")[:16]
        buf[so + 16:so + 32] = name.encode().ljust(16, b"\0")[:16]
        struct.pack_into("<QQIIII", buf, so + 32, saddr, ssize, soff, 2,
                         0, 0)
        struct.pack_into("<I", buf, so + 64, sflags)


def _reloc(rtype, length, pcrel, extern, symnum, addr):
    word = (symnum & 0xFFFFFF) | (pcrel << 24) | (length << 25) | \
        (extern << 27) | (rtype << 28)
    return struct.pack("<iI", addr, word)


def make_kext(root, bundle_id, exec_name, *, data_vmaddr=0x2000,
              with_refs=True, pc_adrp=False, adr_overflow=False):
    """Tiny bundle: __TEXT(1 sec) __DATA_CONST(2) __DATA(1) __LINKEDIT.

    Sections (1-based): 1=__text 2=__const 3=__got 4=__data.
    """
    bundle = os.path.join(root, exec_name + ".kext")
    macos = os.path.join(bundle, "Contents", "MacOS")
    os.makedirs(macos)
    deps = {}
    if with_refs:
        deps = {"com.example.dep": "1.0", "com.apple.kpi.bsd": "1.0"}
    info = {"CFBundleIdentifier": bundle_id,
            "CFBundleExecutable": exec_name,
            "CFBundleVersion": "1", "OSBundleCompatibleVersion": "1.0",
            "OSBundleLibraries": deps}
    with open(os.path.join(bundle, "Contents", "Info.plist"), "wb") as f:
        plistlib.dump(info, f)

    ncmds, sizes = 6, [72 + 80, 72 + 160, 72 + 80, 72, 24, 80]
    hdr = 32 + sum(sizes)
    text_addr = hdr  # __text starts right after the header in __TEXT
    dc_fo, data_fo, le_fo = 0x1000, 0x2000, 0x3000
    data_addr = data_vmaddr
    dc_addr = 0x1000
    le_addr = data_vmaddr + 0x1000 if data_vmaddr != 0x2000 else 0x3000

    buf = bytearray(le_fo + 0x1000)
    struct.pack_into("<IiiIIIII", buf, 0, kcgen.MH_MAGIC_64, 0x0100000C, 0,
                     8, ncmds, sum(sizes), 0, 0)
    off = 32
    text_sect = ("__text", text_addr, 0x100, 0, 0x80000400)
    _cmd_seg(buf, off, "__TEXT", 0, 0x1000, 0, 0x1000, [text_sect]); off += sizes[0]
    const_sect = ("__const", dc_addr, 0x10, dc_fo, 0)
    got_sect = ("__got", dc_addr + 0x10, 0x10, dc_fo + 0x10, 0)
    _cmd_seg(buf, off, "__DATA_CONST", dc_addr, 0x1000, dc_fo, 0x1000,
             [const_sect, got_sect]); off += sizes[1]
    data_sect = ("__data", data_addr, KMOD_SIZE + 0x40, data_fo, 0)
    _cmd_seg(buf, off, "__DATA", data_addr, 0x1000, data_fo, 0x1000,
             [data_sect]); off += sizes[2]
    _cmd_seg(buf, off, "__LINKEDIT", le_addr, 0x1000, le_fo, 0x1000, [])
    off += sizes[3]
    symtab_off = off
    dysym_off = off + 24

    # __text slots: adrp x0; add x0,x0,#0; b; ldr x0,[x1,#0]; ret
    t = text_addr
    struct.pack_into("<IIII", buf, t, 0x90000008, 0x91000108, 0x14000000,
                     0xF9400020)
    struct.pack_into("<I", buf, t + 0x10, 0xD65F03C0)
    if pc_adrp:
        # baked (no reloc entry) cross-segment ADRP x0 -> __DATA_CONST
        # page, add #0x10; plus same-segment ADRP x1 (delta unchanged)
        pc = t + 0x40
        imm = (dc_addr - (pc & ~0xFFF)) >> 12
        adrp = 0x90000009 | ((imm & 3) << 29) | \
            (((imm >> 2) & 0x7FFFF) << 5)
        struct.pack_into("<II", buf, t + 0x40, adrp, 0x91004129)
        struct.pack_into("<II", buf, t + 0x48, 0x90000001, 0x91008021)
    if adr_overflow:
        # baked ADR x0 -> __DATA: encodable at orig layout, >1MB away
        # from the coalesced __PRELINK_DATA home -> must fail loudly
        pc = t + 0x50
        diff = data_addr - pc
        adr = 0x10000000 | ((diff & 3) << 29) | \
            (((diff >> 2) & 0x7FFFF) << 5)
        struct.pack_into("<I", buf, t + 0x50, adr)
    # __const: POINTER_TO_GOT slot at +0 (value 0); __got slot at +0x10
    # __data: +0 ext ptr, +8 local ptr (orig 0x40), kmod_info at +0x80
    struct.pack_into("<Q", buf, data_fo + 8, 0x40)
    ki = data_fo + 0x80
    struct.pack_into("<Qii", buf, ki, 0, 1, 0)
    buf[ki + 16:ki + 16 + len(bundle_id)] = bundle_id.encode()
    struct.pack_into("<Q", buf, ki + 0x80, 0xDEAD)  # sanity marker field

    # symbols: 0 _start 1 _stop 2 _kmod_info 3 _kern_data(U) 4 _dep_func(U)
    #          5 _dep_data(U)   (refs bundle only)
    syms = [("_start", 0x0F, 1, t), ("_stop", 0x0F, 1, t + 0x14),
            ("_kmod_info", 0x0F, 4, data_addr + 0x80)]
    if with_refs:
        syms += [("_kern_data", 0x01, 0, 0), ("_dep_func", 0x01, 0, 0),
                 ("_dep_data", 0x01, 0, 0)]
    else:
        syms += [("_dep_func", 0x0F, 1, t + 0x20),
                 ("_dep_data", 0x0F, 4, data_addr + 0x40)]
    strs = b"\0"
    strx = []
    for name, *_ in syms:
        strx.append(len(strs)); strs += name.encode() + b"\0"
    symoff, stroff = le_fo, le_fo + 16 * len(syms)
    for i, ((name, ntype, nsect, nval), sx) in enumerate(zip(syms, strx)):
        struct.pack_into("<IBBHQ", buf, symoff + i * 16, sx, ntype, nsect,
                         0, nval)
    buf[stroff:stroff + len(strs)] = strs
    struct.pack_into("<II", buf, symtab_off, kcgen.LC_SYMTAB, 24)
    struct.pack_into("<IIII", buf, symtab_off + 8, symoff, len(syms),
                     stroff, len(strs))

    ext, loc = [], []
    if with_refs:
        U, B26, P21, POF, PTG = 0, 2, 3, 4, 7
        ts = text_addr
        ext = [_reloc(P21, 2, 1, 1, 3, ts),          # adrp -> _kern_data
               _reloc(POF, 2, 0, 1, 3, ts + 4),      # add   -> _kern_data
               _reloc(B26, 2, 1, 1, 4, ts + 8),      # b     -> _dep_func
               _reloc(POF, 3, 0, 1, 5, ts + 0xC),    # ldr   -> _dep_data
               _reloc(PTG, 3, 0, 1, 5, dc_addr),     # __const -> GOT slot
               _reloc(U, 3, 0, 1, 5, dc_addr + 0x10),  # __got slot itself
               _reloc(U, 3, 0, 1, 3, data_addr)]     # __data ptr -> kernel
        loc = [_reloc(U, 3, 0, 0, 4, data_addr + 8)]  # local ptr, sect 4
    extoff = stroff + len(strs)
    locoff = extoff + 8 * len(ext)
    for i, r in enumerate(ext):
        buf[extoff + i * 8:extoff + i * 8 + 8] = r
    for i, r in enumerate(loc):
        buf[locoff + i * 8:locoff + i * 8 + 8] = r
    dysym = [0] * 18
    dysym[14], dysym[15], dysym[16], dysym[17] = extoff, len(ext), \
        locoff, len(loc)
    struct.pack_into("<II", buf, dysym_off, kcgen.LC_DYSYMTAB, 80)
    struct.pack_into("<18I", buf, dysym_off + 8, *dysym)

    with open(os.path.join(macos, exec_name), "wb") as f:
        f.write(bytes(buf))
    return bundle


def make_pseudo(root, bundle_id="com.apple.kpi.bsd", version="19.6.0",
                compat="8.0.0"):
    """Flat Info.plist-only library bundle (System.kext PlugIns shape)."""
    bundle = os.path.join(root, bundle_id + ".kext")
    os.makedirs(bundle)
    info = {"CFBundleIdentifier": bundle_id,
            "CFBundleExecutable": "BSDKernel",
            "CFBundleVersion": version,
            "OSBundleCompatibleVersion": compat,
            "OSKernelResource": True}
    with open(os.path.join(bundle, "Info.plist"), "wb") as f:
        plistlib.dump(info, f)
    return bundle


def make_kernel(path):
    segs = [("__TEXT", KTEXT, 0x4000), ("__DATA", KTEXT + 0x4000, 0x4000),
            ("__LINKEDIT", KTEXT + 0x8000, 0x4000)]
    for name in kcgen.KC_SEGMENTS:
        segs.append((name, 0, 0x4000))
    ncmds = len(segs) + 1
    sizes = [72 + 80] * len(segs) + [24]
    hdr = 32 + sum(sizes)
    buf = bytearray(0x4000 * len(segs))
    struct.pack_into("<IiiIIIII", buf, 0, kcgen.MH_MAGIC_64, 0x0100000C, 0,
                     2, ncmds, sum(sizes), 0, 0)
    off = 32
    for i, (name, vmaddr, vmsize) in enumerate(segs):
        fo = i * 0x4000
        sect = [("__kc_" + str(i), vmaddr, vmsize, fo, 0)]
        _cmd_seg(buf, off, name, vmaddr, vmsize, fo, vmsize, sect)
        off += sizes[i]
    strs = b"\0_kern_data\0_kern_func\0"
    symoff = (len(segs) - 1) * 0x4000
    struct.pack_into("<IBBHQ", buf, symoff, 1, 0x0F, 1, 0, KTEXT + 0x123)
    struct.pack_into("<IBBHQ", buf, symoff + 16, 12, 0x0F, 1, 0,
                     KTEXT + 0x200)
    buf[symoff + 32:symoff + 32 + len(strs)] = strs
    struct.pack_into("<IIIIII", buf, off, kcgen.LC_SYMTAB, 24, symoff, 2,
                     symoff + 32, len(strs))
    with open(path, "wb") as f:
        f.write(bytes(buf))
    return path


def _q(buf):
    return struct.unpack_from("<Q", buf)[0]


def _ins(buf, off):
    return struct.unpack_from("<I", buf, off)[0]


class KcgenTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = self.tmp.name
        self.dep = make_kext(root, "com.example.dep", "dep", with_refs=False)
        self.main = make_kext(root, "com.example.main", "main")
        self.kernel = make_kernel(os.path.join(root, "kernel"))
        self.pseudo = make_pseudo(root)

    def _build(self, fmt="coalesced", kernel=True, **kw):
        kw.setdefault("library_bundles", [self.pseudo])
        return kcgen.build_kernelcache(
            self.kernel if kernel else None, [self.dep, self.main], fmt,
            PAGE, [], **kw)

    def test_check_mode_synthetic_kernel_vas(self):
        exp = os.path.join(self.tmp.name, "exp.txt")
        with open(exp, "w") as f:
            # alias form `name:target` (config/*.exports): both sides are
            # exported (generate_linker_exports.sh), so either name
            # resolves; the whole token must not be taken literally.
            f.write("_kern_data:_kern_data_internal\n")
        self.assertEqual(kcgen.read_export_lists([exp]),
                         {"_kern_data", "_kern_data_internal"})
        lines, bad, order, _ = kcgen.check_only(
            [self.dep, self.main], [exp], "coalesced", PAGE,
            library_bundles=[self.pseudo])
        self.assertEqual(bad, {})
        self.assertEqual([k.identifier for k in order],
                         ["com.example.dep", "com.example.main"])
        self.assertTrue(all("kmod_info=0x" in ln and
                            not ln.endswith("=0x0") for ln in lines))
        # without the export, _kern_data must be reported unresolved
        _, bad2, _, _ = kcgen.check_only([self.dep, self.main], [],
                                         "coalesced", PAGE,
                                         library_bundles=[self.pseudo])
        self.assertEqual(bad2.get("com.example.main"), {"_kern_data"})
        # without the pseudo library record, the kpi.bsd dependency fails
        with self.assertRaises(kcgen.KcgenError) as cm:
            kcgen.check_only([self.dep, self.main], [exp], "coalesced",
                             PAGE)
        self.assertIn("com.apple.kpi.bsd not found", str(cm.exception))

    def test_coalesced_relocs(self):
        kernel, order, kc_va, _sizes, kc_data, _r, libs = self._build()
        self.assertEqual([r.identifier for r in libs],
                         ["com.apple.kpi.bsd"])
        self.assertEqual(libs[0].required_by, ["com.example.main"])
        # __PLK_DATA_CONST is last of the three: arm_vm_prot_init's
        # RWNX gap fill starts at its end, so an earlier DATA_CONST
        # would clobber __PLK_TEXT_EXEC to non-executable (cycle150b).
        self.assertLessEqual(kc_va["__PRELINK_TEXT"],
                             kc_va["__PLK_TEXT_EXEC"])
        self.assertLessEqual(kc_va["__PLK_TEXT_EXEC"],
                             kc_va["__PLK_DATA_CONST"])
        main, dep = order[1], order[0]
        text = kc_data["__PRELINK_TEXT"]
        mtext = main.seg_new_vmaddr["__TEXT"]
        moff = mtext - kc_va["__PRELINK_TEXT"]
        ts = moff + (main.macho.sections_flat[0].addr)
        kern_va = KTEXT + 0x123
        dep_func = dep.seg_new_vmaddr["__TEXT"] + \
            (dep.macho.sections_flat[0].addr + 0x20)
        dep_data = dep.seg_new_vmaddr["__DATA"] + \
            (dep.macho.sections_flat[3].addr - dep.macho.segments[2].vmaddr) \
            + 0x40  # _dep_data symbol offset within __data
        # ADRP x0 -> page of kern_va
        pc = mtext + main.macho.sections_flat[0].addr
        imm = (((_ins(text, ts) >> 5) & 0x7FFFF) << 2) | \
            ((_ins(text, ts) >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        self.assertEqual((pc & ~0xFFF) + (imm << 12), kern_va & ~0xFFF)
        self.assertEqual(_ins(text, ts) & 0x1F, 8)  # Rd preserved
        # ADD imm12 unscaled = page offset 0x123
        self.assertEqual((_ins(text, ts + 4) >> 10) & 0xFFF, 0x123)
        # BRANCH26 -> dep_func
        disp = (_ins(text, ts + 8) & 0x3FFFFFF) << 2
        if disp & (1 << 27):
            disp -= 1 << 28
        self.assertEqual(pc + 8 + disp, dep_func)
        # LDR scaled PAGEOFF12 len3 -> imm12 == pageoff>>3 == 0
        self.assertEqual((_ins(text, ts + 0xC) >> 10) & 0xFFF,
                         ((dep_data & 0xFFF) >> 3))
        dc = kc_data["__PLK_DATA_CONST"]
        dcoff = main.seg_new_vmaddr["__DATA_CONST"] - kc_va["__PLK_DATA_CONST"]
        got_va = main.seg_new_vmaddr["__DATA_CONST"] + 0x10
        self.assertEqual(_q(dc[dcoff:dcoff + 8]), got_va)       # PTR_TO_GOT
        self.assertEqual(_q(dc[dcoff + 0x10:dcoff + 0x18]), dep_data)
        data = kc_data["__PRELINK_DATA"]
        doff = main.seg_new_vmaddr["__DATA"] - kc_va["__PRELINK_DATA"]
        self.assertEqual(_q(data[doff:doff + 8]), kern_va)      # UNSIGNED ext
        local_delta = main.seg_new_vmaddr["__DATA"] - \
            main.macho.segments[2].vmaddr
        self.assertEqual(_q(data[doff + 8:doff + 16]), 0x40 + local_delta)
        ki = doff + 0x80
        self.assertEqual(_q(data[ki + kcgen.KMOD_ADDRESS:
                                ki + kcgen.KMOD_ADDRESS + 8]),
                         main.load_addr)
        self.assertEqual(_q(data[ki + kcgen.KMOD_START:ki + kcgen.KMOD_START + 8]),
                         main.symbol_new_va(main.macho.symbol_by_name("_start")))
        # KASLR offsets are relative to __PRELINK_TEXT and cover data ptrs
        blob = plistlib.loads(bytes(kc_data["__PRELINK_INFO"]).rstrip(b"\0"))
        kaslr = blob["_PrelinkLinkKASLROffsets"]
        count = struct.unpack_from("<I", kaslr)[0]
        offs = struct.unpack_from("<%dI" % count, kaslr, 4)
        self.assertIn((main.seg_new_vmaddr["__DATA"] - PRELINK), offs)
        self.assertIn((got_va - PRELINK), offs)
        entries = {e["CFBundleIdentifier"]: e
                   for e in blob["_PrelinkInfoDictionary"]}
        self.assertEqual(entries["com.example.main"]
                         ["_PrelinkKmodInfo"], main.kmod_info_va)
        self.assertEqual(entries["com.example.main"]
                         ["_PrelinkExecutableLoadAddr"], main.load_addr)
        # pseudo record: verbatim Info.plist, no executable payload keys,
        # and it precedes the real kexts in the dictionary
        self.assertEqual(blob["_PrelinkInfoDictionary"][0]
                         ["CFBundleIdentifier"], "com.apple.kpi.bsd")
        pseudo_entry = entries["com.apple.kpi.bsd"]
        self.assertEqual(pseudo_entry["CFBundleVersion"], "19.6.0")
        self.assertEqual(pseudo_entry["OSBundleCompatibleVersion"], "8.0.0")
        self.assertEqual(pseudo_entry["CFBundleExecutable"], "BSDKernel")
        for key in ("_PrelinkExecutableLoadAddr", "_PrelinkExecutableSize",
                    "_PrelinkKmodInfo", "_PrelinkExecutableRelativePath"):
            self.assertNotIn(key, pseudo_entry)

    def test_old_format_flat_and_fileoff(self):
        # __DATA vmaddr (0x4000) != fileoff (0x2000): kmod_info must be
        # patched at its file offset in the flat copy, ext ptr applied,
        # local ptr left for the runtime slide.
        root = os.path.join(self.tmp.name, "old")
        os.makedirs(root)
        dep = make_kext(root, "com.example.dep", "dep", with_refs=False,
                        data_vmaddr=0x4000)
        main = make_kext(root, "com.example.main", "main",
                         data_vmaddr=0x4000)
        _k, order, kc_va, _s, kc_data, _r, _libs = kcgen.build_kernelcache(
            self.kernel, [dep, main], "old", PAGE, [],
            library_bundles=[self.pseudo])
        mk = order[1]
        text = bytes(kc_data["__PRELINK_TEXT"])
        base = mk.load_addr - kc_va["__PRELINK_TEXT"]
        flat = text[base:base + mk.exec_size]
        data_fo = mk.macho.seg_by_name["__DATA"].fileoff
        self.assertEqual(_q(flat[data_fo:data_fo + 8]), KTEXT + 0x123)
        self.assertEqual(_q(flat[data_fo + 8:data_fo + 16]), 0x40)
        ki = data_fo + 0x80
        # pack(4) kmod_info_t offsets (mach/kmod.h pragma pack(4)):
        # address=156, start=180 -- kernel loads address at #0x9c.
        self.assertEqual(kcgen.KMOD_ADDRESS, 156)
        self.assertEqual(kcgen.KMOD_REFERENCE_LIST, 148)
        self.assertEqual(kcgen.KMOD_SIZE, 164)
        self.assertEqual(kcgen.KMOD_HDR_SIZE, 172)
        self.assertEqual(kcgen.KMOD_START, 180)
        self.assertEqual(kcgen.KMOD_STOP, 188)
        self.assertEqual(_q(flat[ki + 156:ki + 164]), mk.load_addr)
        self.assertEqual(_q(flat[ki + 180:ki + 188]),
                         mk.symbol_new_va(mk.macho.symbol_by_name("_start")))

    def test_library_version_incompatible_fails(self):
        # pseudo version 0.5 < requested 1.0: isCompatibleWithVersion fails
        root = os.path.join(self.tmp.name, "lowver")
        os.makedirs(root)
        low = make_pseudo(root, version="0.5", compat="0.1")
        with self.assertRaises(kcgen.KcgenError) as cm:
            self._build(library_bundles=[low])
        self.assertIn("not compatible", str(cm.exception))
        # compat > version also fails (OSKext.cpp:2241 validation mirror)
        root2 = os.path.join(self.tmp.name, "badcompat")
        os.makedirs(root2)
        bad = make_pseudo(root2, version="19.6.0", compat="20.0")
        self.assertFalse(kcgen._library_compatible(
            {"CFBundleVersion": "19.6.0",
             "OSBundleCompatibleVersion": "20.0"}, "1.0")[0])

    def test_library_discovery_skips_missing_system(self):
        # a --kext-dir without System.kext must not fabricate a record;
        # the library check (not a discovery crash) reports the miss
        empty = os.path.join(self.tmp.name, "empty-extensions")
        os.makedirs(empty)
        self.assertEqual(kcgen.discover_library_bundles([], [empty]), [])
        found = kcgen.discover_library_bundles([], [self.tmp.name])
        # tmp root itself has no System.kext either (pseudo is flat here)
        self.assertEqual(found, [])

    def test_pc_relative_rewrite(self):
        # Baked cross-segment ADRP (no reloc entry, as in the staged
        # kexts) must be retargeted to the coalesced segment home;
        # same-segment ADRP keeps its exact encoding.
        root = os.path.join(self.tmp.name, "pcr")
        os.makedirs(root)
        dep = make_kext(root, "com.example.dep", "dep", with_refs=False)
        main_b = make_kext(root, "com.example.main", "main", pc_adrp=True)
        _k, order, kc_va, _s, kc_data, _r, _libs = kcgen.build_kernelcache(
            self.kernel, [dep, main_b], "coalesced", PAGE, [],
            library_bundles=[self.pseudo])
        mk = order[1]
        self.assertGreaterEqual(mk.pc_relocs_fixed, 1)
        text = kc_data["__PRELINK_TEXT"]
        moff = mk.seg_new_vmaddr["__TEXT"] - kc_va["__PRELINK_TEXT"]
        ts = moff + mk.macho.sections_flat[0].addr
        pc = mk.seg_new_vmaddr["__TEXT"] + mk.macho.sections_flat[0].addr \
            + 0x40
        ins = _ins(text, ts + 0x40)
        imm = (((ins >> 5) & 0x7FFFF) << 2) | ((ins >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        self.assertEqual((pc & ~0xFFF) + (imm << 12),
                         mk.seg_new_vmaddr["__DATA_CONST"] & ~0xFFF)
        self.assertEqual(ins & 0x1F, 9)  # Rd preserved (cycle152 bug)
        # same-segment ADRP x1 encoding untouched
        self.assertEqual(_ins(text, ts + 0x48), 0x90000001)

    def test_pc_relative_overflow_fails(self):
        root = os.path.join(self.tmp.name, "pcrovf")
        os.makedirs(root)
        dep = make_kext(root, "com.example.dep", "dep", with_refs=False)
        main_b = make_kext(root, "com.example.main", "main",
                           adr_overflow=True)
        with self.assertRaises(kcgen.KcgenError) as cm:
            kcgen.build_kernelcache(
                self.kernel, [dep, main_b], "coalesced", PAGE, [],
                library_bundles=[self.pseudo])
        self.assertIn("PC-relative ADR", str(cm.exception))

    def test_emit_kernelcache(self):
        kernel, order, kc_va, kc_sizes, kc_data, _r, _libs = self._build()
        out = os.path.join(self.tmp.name, "kernelcache")
        kcgen.emit_kernelcache(kernel, kc_va, kc_sizes, kc_data, out, PAGE)
        parsed = kcgen.MachO(out)
        for name in kcgen.KC_SEGMENTS:
            seg = parsed.seg_by_name[name]
            self.assertEqual(seg.vmaddr, kc_va[name], name)
        texec = parsed.seg_by_name["__PLK_TEXT_EXEC"]
        self.assertEqual((texec.maxprot, texec.initprot), (5, 5))
        # synthetic kexts have no __TEXT_EXEC segment, so that one stays
        # empty; every populated segment must have file bytes
        for name in ("__PRELINK_TEXT", "__PLK_DATA_CONST",
                     "__PRELINK_DATA", "__PRELINK_INFO"):
            self.assertGreater(parsed.seg_by_name[name].filesize, 0, name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
