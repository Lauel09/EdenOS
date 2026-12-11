#!/usr/bin/env python3
# kcgen.py -- portable arm64 kernelcache builder (no Apple kextcache).
#
# Takes an arm64 XNU kernel Mach-O plus arm64 kext bundles and produces a
# prelinked kernelcache: the kext executables are laid out in the kernel's
# __PRELINK_* / __PLK_* segments, every relocation is resolved against the
# kernel exports and the other kexts, and a __PRELINK_INFO plist (the format
# OSKext::initWithPrelinkedInfoDict parses) is emitted.
#
# Formats (xnu 19.6.0, Kernel/xnu/libsa/bootstrap.cpp:215,344ff):
#   coalesced (default, "new kcgen"): kext sections are split by segment
#     across __PRELINK_TEXT (__TEXT), __PLK_DATA_CONST (__DATA_CONST),
#     __PLK_TEXT_EXEC (__TEXT_EXEC), __PRELINK_DATA (__DATA) and
#     __PLK_LINKEDIT (__LINKEDIT); relocated pointers are listed in
#     _PrelinkLinkKASLROffsets so the kernel slide can be applied at boot.
#     This matches osfmk/arm64/arm_vm_init.c's new-layout protections
#     (arm_vm_prot_finalize makes __PRELINK_TEXT/__PLK_DATA_CONST RNX).
#   old: each kext Mach-O is copied verbatim into __PRELINK_TEXT; local
#     relocations are left for OSKext::slidePrelinkedExecutable to slide
#     at boot (it fails the boot if external relocations remain, so kcgen
#     still applies and clears those). Coalesced also rewrites baked
#     PC-relative insns (no reloc entries in these binaries) whose
#     cross-segment distance the split layout changes.
#
# Runs on macOS and Linux with the stdlib only. See Docs/arm64/A6.md.
import argparse
import json
import plistlib
import struct
import sys
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_ARM64 = 0x0100000C
LC_SEGMENT_64 = 0x19
LC_SYMTAB = 0x2
LC_DYSYMTAB = 0xB
LC_UUID = 0x1B
# Kernel EXTERNAL_HEADERS/mach-o/loader.h:300 uses plain 0x1e (the
# staged kexts carry 0x1e); accept the SDK LC_REQ_DYLD variant too.
LC_SEGMENT_SPLIT_INFO = 0x1E
LC_DYLD_INFO_ONLY = 0x80000022
LC_DYLD_CHAINED_FIXUPS = 0x80000034
LC_DYLD_EXPORTS_TRIE = 0x80000033

N_TYPE = 0x0E
N_UNDF = 0x0
N_ABS = 0x2
N_SECT = 0xE
N_EXT = 0x01
N_STAB = 0xE0

S_ZEROFILL = 0x1
S_GB_ZEROFILL = 0xC

R_SCATTERED = 0x80000000

# ARM64_RELOC_* (Kernel/xnu/EXTERNAL_HEADERS/mach-o/arm64/reloc.h:28-40)
ARM64_RELOC_UNSIGNED = 0
ARM64_RELOC_SUBTRACTOR = 1
ARM64_RELOC_BRANCH26 = 2
ARM64_RELOC_PAGE21 = 3
ARM64_RELOC_PAGEOFF12 = 4
ARM64_RELOC_GOT_LOAD_PAGE21 = 5
ARM64_RELOC_GOT_LOAD_PAGEOFF12 = 6
ARM64_RELOC_POINTER_TO_GOT = 7
ARM64_RELOC_TLVP_LOAD_PAGE21 = 8
ARM64_RELOC_TLVP_LOAD_PAGEOFF12 = 9
ARM64_RELOC_ADDEND = 10

# Kernel link-time VAs (Kernel/xnu/makedefs/MakeInc.def:632-633
# LDFLAGS_KERNEL_GENARM64: -segaddr,__PRELINK_TEXT / -image_base).
DEFAULT_PRELINK_TEXT_VA = 0xFFFFFFF004004000
DEFAULT_KERNEL_TEXT_VA = 0xFFFFFFF007004000
PAGE = 0x4000

KPI_IDS = {
    "com.apple.kpi.mach", "com.apple.kpi.bsd", "com.apple.kpi.libkern",
    "com.apple.kpi.iokit", "com.apple.kpi.private", "com.apple.kpi.dsep",
    "com.apple.kpi.unsupported", "com.apple.kpi.kasan",
}

SEG_TO_KC_COALESCED = {
    "__TEXT": "__PRELINK_TEXT",
    "__TEXT_EXEC": "__PLK_TEXT_EXEC",
    "__DATA_CONST": "__PLK_DATA_CONST",
    "__DATA": "__PRELINK_DATA",
    "__LINKEDIT": "__PLK_LINKEDIT",
}
KC_SEGMENTS = ["__PRELINK_TEXT", "__PLK_DATA_CONST", "__PLK_TEXT_EXEC",
               "__PRELINK_DATA", "__PLK_LINKEDIT", "__PRELINK_INFO"]

# kmod_info_t field offsets, LP64 #pragma pack(4)
# (Kernel/xnu/osfmk/mach/kmod.h:70,87-100; kernel disasm loads
# address via ldur [kmod_info,#0x9c] in OSKext::setVMAttributes).
KMOD_NEXT = 0
KMOD_INFO_VERSION = 8
KMOD_ID = 12
KMOD_NAME = 16
KMOD_VERSION = 80
KMOD_REFERENCE_COUNT = 144
KMOD_REFERENCE_LIST = 148
KMOD_ADDRESS = 156
KMOD_SIZE = 164
KMOD_HDR_SIZE = 172
KMOD_START = 180
KMOD_STOP = 188


class KcgenError(Exception):
    pass


# OSKextVersion encoding (Kernel/xnu/libkern/OSKextVersion.c:40-61,386-392):
# major*10^12 + minor*10^8 + revision*10^4 + stage*1000 + stage_level;
# stages d=1 a=3 b=5 f/fc=7 release=9; -1 = invalid. At most 4 digits
# per numeric component and 3 stage-level digits (level <= 255); the C
# scanner stops (successfully) at the first space/tab/CR/LF.
_VERS_STAGES = {"d": 1, "a": 3, "b": 5, "f": 7}


def parse_osx_version(s):
    """Mirror OSKextParseVersionString; return -1 for an invalid string."""
    if not isinstance(s, str) or not s:
        return -1
    cut = min([i for i, c in enumerate(s) if c in " \t\r\n"] or [len(s)])
    s = s[:cut]
    if not s or not ("0" <= s[0] <= "9"):
        return -1
    n = len(s)
    comps = [0, 0, 0]
    i = 0
    stage = 9
    level = 0
    for ci in range(3):
        start = i
        while i < n and "0" <= s[i] <= "9" and i - start < 4:
            i += 1
        if i < n and "0" <= s[i] <= "9":
            return -1  # more than 4 digits in this component
        comps[ci] = int(s[start:i]) if i > start else 0
        if i >= n:
            break
        if s[i] == ".":
            if ci == 2:
                return -1
            i += 1
            continue
        break
    if i < n:
        c = s[i]
        if c in ("d", "a", "b"):
            stage = _VERS_STAGES[c]
            i += 1
        elif c == "f":
            if i + 2 < n and s[i + 1] == "c" and "0" <= s[i + 2] <= "9":
                stage = 7
                i += 2
            elif i + 1 < n and "0" <= s[i + 1] <= "9":
                stage = 7
                i += 1
            else:
                return -1
        else:
            return -1
        start = i
        while i < n and "0" <= s[i] <= "9" and i - start < 3:
            i += 1
        if i == start:
            return -1  # stage letter with no stage-level digit
        level = int(s[start:i])
        if i < n or level > 255 or (stage == 7 and level == 0):
            return -1
    return (comps[0] * 1000000000000 + comps[1] * 100000000 +
            comps[2] * 10000 + stage * 1000 + level)


def _library_compatible(info, req_version_str):
    """OSKext::isCompatibleWithVersion (OSKext.cpp:4042-4050).

    Returns (ok, detail). `info` is the provider's Info.plist dict and
    req_version_str its OSBundleLibraries value (a minimum version).
    """
    req = parse_osx_version(req_version_str)
    if req < 0:
        return False, f"invalid requested version {req_version_str!r}"
    version = parse_osx_version(info.get("CFBundleVersion"))
    compat_s = info.get("OSBundleCompatibleVersion")
    compat = parse_osx_version(compat_s) if compat_s is not None else -1
    if compat > -1 and version > -1 and compat <= version and req <= version:
        return True, ""
    return False, (f"provider CFBundleVersion="
                   f"{info.get('CFBundleVersion')!r} "
                   f"OSBundleCompatibleVersion={compat_s!r} "
                   f"does not satisfy requested {req_version_str!r}")


def _is_zerofill(sec):
    # section type is the low byte of flags; S_MOD_INIT_FUNC_POINTERS (9)
    # has bit 0 set but is not zerofill, so compare the type, not bits.
    return (sec.flags & 0xFF) in (S_ZEROFILL, S_GB_ZEROFILL)


def align_up(x, a):
    return (x + a - 1) & ~(a - 1)


def cstr(buf, off):
    end = buf.index(b"\0", off)
    return buf[off:end].decode("utf-8", "replace")


class Section:
    __slots__ = ("sectname", "segname", "addr", "size", "offset", "align",
                 "flags", "reserved1", "reserved2", "reserved3", "cmd_off")

    def __init__(self, buf, off):
        self.sectname = cstr(buf, off).split("\0")[0]
        self.segname = cstr(buf, off + 16).split("\0")[0]
        (self.addr, self.size) = struct.unpack_from("<QQ", buf, off + 32)
        self.offset = struct.unpack_from("<I", buf, off + 48)[0]
        # section_64: ... offset@48, align@52, reloff@56, nreloc@60,
        # flags@64, reserved1@68, reserved2@72, reserved3@76.
        self.align = struct.unpack_from("<I", buf, off + 52)[0]
        (self.flags, self.reserved1, self.reserved2,
         self.reserved3) = struct.unpack_from("<IIII", buf, off + 64)
        self.cmd_off = off


class Segment:
    __slots__ = ("segname", "vmaddr", "vmsize", "fileoff", "filesize",
                 "maxprot", "initprot", "nsects", "flags", "sections",
                 "cmd_off", "nsect_off")

    def __init__(self, buf, off):
        self.segname = cstr(buf, off + 8).split("\0")[0]
        (self.vmaddr, self.vmsize, self.fileoff,
         self.filesize) = struct.unpack_from("<QQQQ", buf, off + 24)
        (self.maxprot, self.initprot, self.nsects,
         self.flags) = struct.unpack_from("<IIII", buf, off + 56)
        self.cmd_off = off
        self.nsect_off = off + 64
        self.sections = [Section(buf, off + 72 + 80 * i)
                         for i in range(self.nsects)]


class Symbol:
    __slots__ = ("name", "n_type", "n_sect", "n_desc", "n_value")

    def __init__(self, name, n_type, n_sect, n_desc, n_value):
        self.name = name
        self.n_type = n_type
        self.n_sect = n_sect
        self.n_desc = n_desc
        self.n_value = n_value

    @property
    def defined(self):
        return (self.n_type & N_TYPE) != N_UNDF and not (self.n_type & N_STAB)

    @property
    def external_defined(self):
        return self.defined and (self.n_type & N_EXT) != 0

    @property
    def is_abs(self):
        return (self.n_type & N_TYPE) == N_ABS


class Reloc:
    __slots__ = ("r_address", "r_symbolnum", "r_pcrel", "r_length",
                 "r_extern", "r_type", "entry_off")

    def __init__(self, buf, off):
        self.r_address, word = struct.unpack_from("<iI", buf, off)
        self.r_symbolnum = word & 0xFFFFFF
        self.r_pcrel = (word >> 24) & 1
        self.r_length = (word >> 25) & 3
        self.r_extern = (word >> 27) & 1
        self.r_type = (word >> 28) & 0xF
        self.entry_off = off

    @property
    def scattered(self):
        return (self.r_address & R_SCATTERED) != 0


class MachO:
    """Minimal Mach-O 64-bit LE parser (arm64), enough for kcgen."""

    def __init__(self, path, data=None):
        self.path = str(path)
        self.data = bytearray(data) if data is not None else bytearray(
            Path(path).read_bytes())
        if len(self.data) < 32:
            raise KcgenError(f"{self.path}: too small for a Mach-O header")
        (magic, cputype, cpusubtype, filetype, ncmds, sizeofcmds, flags,
         _reserved) = struct.unpack_from("<IiiIIIII", self.data, 0)
        if magic != MH_MAGIC_64:
            raise KcgenError(f"{self.path}: not a Mach-O 64-bit file "
                             f"(magic {magic:#x})")
        if cputype & 0xFFFFFFFF != CPU_TYPE_ARM64:
            raise KcgenError(f"{self.path}: not arm64 (cputype {cputype:#x})")
        self.filetype = filetype
        self.ncmds = ncmds
        self.sizeofcmds = sizeofcmds
        self.hdr_size = 32 + sizeofcmds
        self.segments = []
        self.symtab_cmd = None
        self.dysymtab_cmd = None
        self.has_split_info = False
        off = 32
        self.cmd_offsets = []
        for _ in range(ncmds):
            cmd, cmdsize = struct.unpack_from("<II", self.data, off)
            if cmdsize < 8 or off + cmdsize > len(self.data):
                raise KcgenError(f"{self.path}: bad load command at {off}")
            self.cmd_offsets.append((cmd, off, cmdsize))
            if cmd == LC_SEGMENT_64:
                self.segments.append(Segment(self.data, off))
            elif cmd == LC_SYMTAB:
                self.symtab_cmd = struct.unpack_from("<IIII", self.data, off + 8)
            elif cmd == LC_DYSYMTAB:
                self.dysymtab_cmd = struct.unpack_from("<18I", self.data, off + 8)
            elif cmd in (LC_SEGMENT_SPLIT_INFO,
                         LC_SEGMENT_SPLIT_INFO | 0x80000000):
                self.has_split_info = True
            elif cmd == LC_DYLD_CHAINED_FIXUPS:
                raise KcgenError(
                    f"{self.path}: LC_DYLD_CHAINED_FIXUPS present; chained "
                    "fixups are not used by this tree's kext bundles and "
                    "are not supported by kcgen")
            elif cmd in (LC_DYLD_INFO_ONLY, LC_DYLD_EXPORTS_TRIE):
                raise KcgenError(
                    f"{self.path}: dyld info load command {cmd:#x} present; "
                    "kcgen only handles dysymtab-relocated kext bundles")
            off += cmdsize
        self.symbols = self._read_symbols()
        self.sections_flat = [s for seg in self.segments for s in seg.sections]
        self.seg_by_name = {s.segname: s for s in self.segments}

    def _read_symbols(self):
        if not self.symtab_cmd:
            return []
        symoff, nsyms, stroff, strsize = self.symtab_cmd
        out = []
        for i in range(nsyms):
            n_strx, n_type, n_sect, n_desc, n_value = struct.unpack_from(
                "<IBBHQ", self.data, symoff + i * 16)
            name = cstr(self.data, stroff + n_strx) if n_strx else ""
            out.append(Symbol(name, n_type, n_sect, n_desc, n_value))
        return out

    def relocs(self):
        """(external, local) relocation entries from LC_DYSYMTAB."""
        if not self.dysymtab_cmd:
            return [], []
        d = self.dysymtab_cmd
        ext = [Reloc(self.data, d[14] + i * 8) for i in range(d[15])]
        loc = [Reloc(self.data, d[16] + i * 8) for i in range(d[17])]
        return ext, loc

    def defined_globals(self):
        return {s.name: s for s in self.symbols
                if s.external_defined and s.name}

    def symbol_by_name(self, name):
        for s in self.symbols:
            if s.name == name and s.defined:
                return s
        return None

    def segment_for_va(self, va):
        for seg in self.segments:
            if seg.vmaddr <= va < seg.vmaddr + max(seg.vmsize, seg.filesize):
                return seg
        return None

    def section_for_va(self, va):
        for sec in self.sections_flat:
            if sec.addr <= va < sec.addr + sec.size:
                return sec
        return None

    def read_at_va(self, va, size):
        sec = self.section_for_va(va)
        if sec is None:
            raise KcgenError(f"{self.path}: VA {va:#x} not in any section")
        if _is_zerofill(sec):
            raise KcgenError(f"{self.path}: VA {va:#x} in zerofill section "
                             f"{sec.segname},{sec.sectname}")
        off = sec.offset + (va - sec.addr)
        return bytes(self.data[off:off + size])

    def write_at_va(self, va, blob):
        sec = self.section_for_va(va)
        if sec is None:
            raise KcgenError(f"{self.path}: write VA {va:#x} not in a section")
        if _is_zerofill(sec):
            raise KcgenError(f"{self.path}: write VA {va:#x} in zerofill")
        off = sec.offset + (va - sec.addr)
        self.data[off:off + len(blob)] = blob


class Kext:
    def __init__(self, bundle_path):
        self.bundle = Path(bundle_path)
        plist_path = self.bundle / "Contents" / "Info.plist"
        if not plist_path.exists():
            raise KcgenError(f"{self.bundle}: no Contents/Info.plist")
        with open(plist_path, "rb") as f:
            self.info = plistlib.load(f)
        self.identifier = self.info.get("CFBundleIdentifier", "")
        exec_name = self.info.get("CFBundleExecutable", "")
        if not exec_name:
            raise KcgenError(f"{self.bundle}: no CFBundleExecutable")
        exec_path = self.bundle / "Contents" / "MacOS" / exec_name
        if not exec_path.exists():
            raise KcgenError(f"{exec_path}: executable missing")
        self.exec_path = exec_path
        self.exec_relpath = f"Contents/MacOS/{exec_name}"
        self.macho = MachO(exec_path)
        self.deps = [d for d in self.info.get("OSBundleLibraries", {})
                     if d not in KPI_IDS]
        # orig VA -> new VA translation is filled in by layout().
        self.seg_new_vmaddr = {}
        self.load_addr = 0
        self.exec_size = 0
        self.kmod_info_va = 0
        self.kaslr_offsets = []
        self.pc_relocs_fixed = 0

    def translate_va(self, orig_va):
        """Map an original (base-0) VA to its kernelcache VA."""
        seg = self.macho.segment_for_va(orig_va)
        if seg is None:
            raise KcgenError(f"{self.identifier}: VA {orig_va:#x} outside "
                             "its segments")
        return self.seg_new_vmaddr[seg.segname] + (orig_va - seg.vmaddr)

    def symbol_new_va(self, sym):
        if sym.is_abs:
            return sym.n_value
        if sym.n_sect == 0:
            raise KcgenError(f"{self.identifier}: symbol {sym.name} has no "
                             "section")
        sec = self.macho.sections_flat[sym.n_sect - 1]
        seg = self.macho.seg_by_name[sec.segname]
        return self.seg_new_vmaddr[seg.segname] + (sym.n_value - seg.vmaddr)


class PseudoKext:
    """A library (pseudo-)kext record: Info.plist only, no linked payload.

    System.kext PlugIns (com.apple.kpi.bsd etc.) are flat bundles
    (Info.plist at the bundle root, optional symbolset executable beside
    it); their symbols live in the kernel itself. The kernel registers
    them from __PRELINK_INFO with no _PrelinkExecutableLoadAddr:
    OSKernelResource=true marks them kernel components/interfaces
    (OSKext.cpp setInfoDictionaryAndPath:2272-2280), slidePrelinked-
    Executable accepts a NULL linkedExecutable, and load() reaches
    register_kmod, which allocates the fake kmod_info dependents'
    reference lists dereference. The Info.plist is emitted verbatim
    (including CFBundleExecutable, which makes declaresExecutable()
    true and takes that path) plus _PrelinkBundlePath; no executable
    is laid out in the prelink segments. Requires CFBundleVersion and
    OSBundleCompatibleVersion to pass the library check.
    """

    def __init__(self, bundle_path):
        self.bundle = Path(bundle_path)
        plist_path = None
        for cand in (self.bundle / "Contents" / "Info.plist",
                     self.bundle / "Info.plist"):
            if cand.exists():
                plist_path = cand
                break
        if plist_path is None:
            raise KcgenError(f"{self.bundle}: no Info.plist (flat or "
                             "Contents/ layout)")
        with open(plist_path, "rb") as f:
            self.info = plistlib.load(f)
        self.identifier = self.info.get("CFBundleIdentifier", "")
        if not self.identifier:
            raise KcgenError(f"{self.bundle}: no CFBundleIdentifier")
        self.required_by = []

    def prelink_entry(self):
        entry = dict(self.info)
        entry["_PrelinkBundlePath"] = str(self.bundle)
        return entry


def _expand_library_paths(paths):
    """System.kext dirs expand to their PlugIns/*.kext; bundles pass through."""
    out = []
    for p in paths:
        p = Path(p)
        plugins = p / "PlugIns"
        if plugins.is_dir():
            out.extend(sorted(q for q in plugins.glob("*.kext") if q.is_dir()))
        else:
            out.append(p)
    return out


def load_library_records(paths):
    """Build PseudoKext records by id; duplicate ids are an error."""
    records = {}
    for p in _expand_library_paths(paths):
        rec = PseudoKext(p)
        if rec.identifier in records:
            raise KcgenError(
                f"duplicate library kext id {rec.identifier}: "
                f"{records[rec.identifier].bundle} and {rec.bundle}")
        records[rec.identifier] = rec
    return records


def _is_library_bundle(path):
    """True for a flat bundle or a System.kext-style container dir."""
    p = Path(path)
    return (p / "Info.plist").exists() or (p / "PlugIns").is_dir()


def discover_library_bundles(explicit_paths, kext_dirs, kernel_path=None):
    """Locate pseudo/library bundles for the staged set.

    Sources, in order: explicit --library-kext/--kext paths, then
    <kext-dir>/System.kext/PlugIns for each --kext-dir, then the
    kernel-relative <Kernels>/../Extensions/System.kext/PlugIns.
    """
    found = []
    seen = set()

    def add(p):
        r = str(Path(p).resolve())
        if r not in seen:
            seen.add(r)
            found.append(Path(p))

    for p in _expand_library_paths(explicit_paths):
        add(p)
    for d in kext_dirs or []:
        cand = Path(d) / "System.kext"
        if cand.is_dir():
            for p in _expand_library_paths([cand]):
                add(p)
    if kernel_path:
        cand = Path(kernel_path).parent.parent / "Extensions" / "System.kext"
        if cand.is_dir():
            for p in _expand_library_paths([cand]):
                add(p)
    return found


def check_library_dependencies(kexts, library_records):
    """Fail if any OSBundleLibraries entry is unsatisfied in the kc.

    Mirrors OSKext::resolveDependencies: the library id must be
    registered (a real kext in the set, or a selected pseudo record)
    and isCompatibleWithVersion(requested) must hold. Pseudo records
    are selected transitively from the real kexts' requirements.
    Returns (selected_records_sorted, failures).
    """
    real_ids = {k.identifier for k in kexts}
    providers = {k.identifier: k.info for k in kexts}
    for rid, rec in library_records.items():
        providers.setdefault(rid, rec.info)
    selected = {}
    queue = []
    for k in kexts:
        for lib_id in (k.info.get("OSBundleLibraries") or {}):
            if lib_id not in real_ids:
                queue.append((lib_id, k.identifier))
    failures = []
    seen_req = set()
    while queue:
        lib_id, requirer_id = queue.pop(0)
        rec = library_records.get(lib_id)
        if rec is None:
            continue  # reported below as not found
        if requirer_id not in rec.required_by:
            rec.required_by.append(requirer_id)
        if lib_id in selected:
            continue
        selected[lib_id] = rec
        for dep_id in (rec.info.get("OSBundleLibraries") or {}):
            if dep_id not in real_ids:
                queue.append((dep_id, lib_id))

    def check(requirer_id, libs):
        for lib_id, req_ver in sorted((libs or {}).items()):
            if (requirer_id, lib_id) in seen_req:
                continue
            seen_req.add((requirer_id, lib_id))
            info = providers.get(lib_id)
            if info is None or (lib_id not in real_ids
                                and lib_id not in selected):
                failures.append(
                    f"{requirer_id}: library kext {lib_id} not found "
                    f"(requested v{req_ver})")
                continue
            ok, detail = _library_compatible(info, req_ver)
            if not ok:
                failures.append(
                    f"{requirer_id}: library kext {lib_id} not "
                    f"compatible with requested version {req_ver} "
                    f"({detail})")

    for k in kexts:
        check(k.identifier, k.info.get("OSBundleLibraries"))
    for lib_id in sorted(selected):
        check(lib_id, selected[lib_id].info.get("OSBundleLibraries"))
    return [selected[k] for k in sorted(selected)], failures


def discover_kexts(kext_paths, kext_dirs):
    bundles = []
    for d in kext_dirs:
        d = Path(d)
        if not d.is_dir():
            raise KcgenError(f"{d}: not a directory")
        # skip flat containers like System.kext (PlugIns hold the real
        # bundles); explicit --kext paths are still validated strictly.
        found = sorted(p for p in d.glob("*.kext") if p.is_dir()
                       and (p / "Contents" / "Info.plist").exists())
        if not found:
            raise KcgenError(f"{d}: no .kext bundles found")
        bundles.extend(found)
    for p in kext_paths:
        bundles.append(Path(p))
    # de-duplicate by resolved path, keep order
    seen = set()
    out = []
    for b in bundles:
        r = str(b.resolve())
        if r not in seen:
            seen.add(r)
            out.append(b)
    return out


def topo_sort(kexts):
    """Dependencies (within the set) first; com.apple.kpi.* are kernel."""
    by_id = {}
    for k in kexts:
        if k.identifier in by_id:
            raise KcgenError(f"duplicate bundle id {k.identifier}")
        by_id[k.identifier] = k
    order = []
    state = {}

    def visit(k, stack):
        s = state.get(k.identifier, 0)
        if s == 2:
            return
        if s == 1:
            raise KcgenError("dependency cycle: " +
                             " -> ".join(stack + [k.identifier]))
        state[k.identifier] = 1
        for dep in k.deps:
            if dep in by_id:
                visit(by_id[dep], stack + [k.identifier])
        state[k.identifier] = 2
        order.append(k)

    for k in kexts:
        visit(k, [])
    return order, by_id


def read_export_lists(paths):
    names = set()
    for p in paths:
        if not Path(p).exists():
            raise KcgenError(f"{p}: export list not found")
        for line in Path(p).read_text(errors="replace").splitlines():
            line = line.strip()
            if line and not line.startswith("#"):
                # .exports entries are `name` or an alias `name:target`;
                # the kernel linker exports both sides
                # (config/generate_linker_exports.sh prints $1 and $2),
                # and kexts import either name.
                for name in line.split()[0].split(":"):
                    if name:
                        names.add(name)
    return names


class Resolver:
    def __init__(self, kexts, by_id, kernel_symbols, kernel_export_names,
                 strict=True):
        self.kexts = kexts
        self.by_id = by_id
        self.kernel_symbols = kernel_symbols  # name -> VA (may be {})
        self.kernel_export_names = kernel_export_names  # set of names
        self.strict = strict
        self.unresolved = {}  # kext id -> set(names)
        self.providers = {}   # (kext id, sym) -> provider description

    def resolve(self, kext, sym_name):
        """Return VA, or None if kernel-export-list-only (check mode)."""
        own = kext.macho.symbol_by_name(sym_name)
        if own is not None:
            va = kext.symbol_new_va(own)
            self.providers[(kext.identifier, sym_name)] = "self"
            return va
        # direct/transitive deps first, then any other kext in the set
        candidates = [self.by_id[d] for d in kext.deps if d in self.by_id]
        candidates += [k for k in self.kexts if k not in candidates]
        hits = []
        for dep in candidates:
            sym = dep.macho.symbol_by_name(sym_name)
            if sym is not None and sym.external_defined:
                hits.append((dep, dep.symbol_new_va(sym)))
        if sym_name in self.kernel_symbols:
            hits.append((None, self.kernel_symbols[sym_name]))
        if hits:
            # Prefer a kext dependency over the kernel only if the kext is
            # a declared dependency; kernel wins ties otherwise. Any
            # duplicate provider across kexts is an error.
            kext_hits = [(d, v) for d, v in hits if d is not None]
            kernel_hits = [(d, v) for d, v in hits if d is None]
            if len(kext_hits) > 1:
                ids = ", ".join(d.identifier for d, _ in kext_hits)
                raise KcgenError(
                    f"{kext.identifier}: symbol {sym_name} defined by "
                    f"multiple kexts: {ids}")
            if kernel_hits and kext_hits:
                dep, va = kext_hits[0]
                if dep.identifier not in kext.deps:
                    self.providers[(kext.identifier, sym_name)] = "kernel"
                    return kernel_hits[0][1]
                self.providers[(kext.identifier, sym_name)] = dep.identifier
                return va
            if kext_hits:
                dep, va = kext_hits[0]
                self.providers[(kext.identifier, sym_name)] = dep.identifier
                return va
            self.providers[(kext.identifier, sym_name)] = "kernel"
            return kernel_hits[0][1]
        if sym_name in self.kernel_export_names:
            self.providers[(kext.identifier, sym_name)] = \
                "kernel (exports list, VA unknown)"
            return None
        self.unresolved.setdefault(kext.identifier, set()).add(sym_name)
        return None

    def check_done_strict(self, allow_unresolved_kernel=False):
        if self.unresolved and not allow_unresolved_kernel:
            lines = []
            for kid in sorted(self.unresolved):
                names = sorted(self.unresolved[kid])
                lines.append(f"  {kid}: {len(names)} unresolved: " +
                             ", ".join(names[:20]) +
                             (" ..." if len(names) > 20 else ""))
            raise KcgenError("unresolved symbols:\n" + "\n".join(lines))
        if self.unresolved and allow_unresolved_kernel:
            total = sum(len(v) for v in self.unresolved.values())
            print(f"kcgen: warning: {total} unresolved symbol(s) left "
                  "unrelocated (--allow-unresolved-kernel)",
                  file=sys.stderr)


class _SkipReloc(Exception):
    """Tolerant mode: this reloc's target is unresolved; leave bytes."""


def apply_relocs(kext, resolver, image, apply_local, page,
                 tolerant_unresolved=False):
    """Apply relocations into `image` (orig-VA -> (buffer, offset) map).

    image: dict segname -> bytearray of that segment's new home content.
    Every applied absolute (UNSIGNED) location is recorded for the
    coalesced KASLR offset list.
    Returns (n_ext, n_loc_applied).
    """
    m = kext.macho
    ext_rel, loc_rel = m.relocs()

    # GOT slot map: symbol -> VA of its __got slot (filled by UNSIGNED ext
    # relocs located in a __got section). Needed for POINTER_TO_GOT and
    # GOT_LOAD_PAGE* relocs.
    got_slots = {}
    for r in ext_rel:
        if r.scattered:
            continue
        sec = m.section_for_va(r.r_address)
        if sec is not None and sec.sectname == "__got" and \
                r.r_type == ARM64_RELOC_UNSIGNED:
            sym = m.symbols[r.r_symbolnum]
            got_slots[sym.name] = kext.translate_va(r.r_address)

    def loc_of(orig_va):
        seg = m.segment_for_va(orig_va)
        if seg is None:
            raise KcgenError(f"{kext.identifier}: reloc at {orig_va:#x} "
                             "outside segments")
        sec = m.section_for_va(orig_va)
        if sec is not None and (_is_zerofill(sec)):
            raise KcgenError(f"{kext.identifier}: reloc at {orig_va:#x} in "
                             f"zerofill section {sec.segname},{sec.sectname}")
        buf = image[seg.segname]
        # image[seg] is the segment's file bytes; index is VA - vmaddr
        # (for kext bundles vmaddr and fileoff often coincide, not always).
        return buf, (orig_va - seg.vmaddr), kext.translate_va(orig_va)

    def read64(buf, off):
        return struct.unpack_from("<Q", buf, off)[0]

    def write64(buf, off, val):
        struct.pack_into("<Q", buf, off, val & 0xFFFFFFFFFFFFFFFF)

    def target_va(r):
        """Resolved VA for an external reloc, checking the symbol exists."""
        sym = m.symbols[r.r_symbolnum]
        if not sym.name:
            raise KcgenError(f"{kext.identifier}: ext reloc with empty "
                             "symbol name")
        va = resolver.resolve(kext, sym.name)
        if va is None:
            if tolerant_unresolved:
                raise _SkipReloc()
            if (kext.identifier in resolver.unresolved and
                    sym.name in resolver.unresolved.get(kext.identifier, ())):
                raise KcgenError(
                    f"{kext.identifier}: cannot resolve {sym.name} "
                    f"(reloc at {r.r_address:#x}); provider missing")
            raise KcgenError(
                f"{kext.identifier}: no VA for {sym.name} in check mode "
                "(kernel Mach-O required to link)")
        return va, sym

    n_ext = 0
    kaslr = []

    def process(r, addend, got_va):
        nonlocal n_ext
        if r.scattered:
            raise KcgenError(f"{kext.identifier}: scattered reloc at "
                             f"{r.r_address:#x} not supported")
        buf, off, new_loc_va = loc_of(r.r_address)
        t = r.r_type
        if t == ARM64_RELOC_UNSIGNED and r.r_length == 3 and not r.r_pcrel:
            if r.r_extern:
                va, _ = target_va(r)
                write64(buf, off, read64(buf, off) + va + addend)
                n_ext += 1
            else:
                if not apply_local:
                    return
                sec = m.sections_flat[r.r_symbolnum - 1]
                seg = m.seg_by_name[sec.segname]
                delta = kext.seg_new_vmaddr[seg.segname] - seg.vmaddr
                write64(buf, off, read64(buf, off) + delta + addend)
            kaslr.append(new_loc_va)
        elif t == ARM64_RELOC_BRANCH26 and r.r_length == 2 and r.r_pcrel:
            if not r.r_extern and not apply_local:
                return  # old format: runtime slide preserves pcrel disp
            va, _ = target_va(r) if r.r_extern else (None, None)
            if va is None:
                sec = m.sections_flat[r.r_symbolnum - 1]
                va = kext.translate_va(sec.addr)
            instr = struct.unpack_from("<I", buf, off)[0]
            imm = (instr & 0x03FFFFFF) << 2
            if imm & (1 << 27):  # sign-extend the 28-bit displacement
                imm -= (1 << 28)
            if not r.r_extern:
                # local: orig target = orig pc + orig disp; translate it
                va = kext.translate_va(r.r_address + imm) + addend
                disp = va - new_loc_va
            else:
                disp = va + addend + imm - new_loc_va
            if disp % 4 or abs(disp) >= (128 * 1024 * 1024):
                raise KcgenError(f"{kext.identifier}: BRANCH26 overflow at "
                                 f"{r.r_address:#x}")
            struct.pack_into("<I", buf, off,
                             (instr & 0xFC000000) | ((disp >> 2) & 0x03FFFFFF))
        elif t in (ARM64_RELOC_PAGE21, ARM64_RELOC_GOT_LOAD_PAGE21) and \
                r.r_length == 2 and r.r_pcrel:
            if not r.r_extern and t == ARM64_RELOC_PAGE21 and \
                    not apply_local:
                return  # old format: runtime slide preserves pcrel disp
            va, _ = target_va(r) if r.r_extern else (None, None)
            if va is None:
                sec = m.sections_flat[r.r_symbolnum - 1]
                va = kext.translate_va(sec.addr)
            if t == ARM64_RELOC_GOT_LOAD_PAGE21:
                sym = m.symbols[r.r_symbolnum]
                if sym.name not in got_slots:
                    raise KcgenError(f"{kext.identifier}: GOT_LOAD_PAGE21 "
                                     f"for {sym.name} has no __got slot")
                va = got_slots[sym.name]
            instr = struct.unpack_from("<I", buf, off)[0]
            # ADRP granularity is architecturally 4K, independent of the
            # kernel page size: mask is 0xFFF, not page-1.
            page_delta = ((va + addend) & ~0xFFF) - (new_loc_va & ~0xFFF)
            if abs(page_delta) >= (1 << 32):
                raise KcgenError(f"{kext.identifier}: PAGE21 overflow at "
                                 f"{r.r_address:#x}")
            imm = (page_delta >> 12) & 0x1FFFFF
            # adrp: immlo in bits 30-29, immhi in bits 23-5.
            instr = (instr & 0x9F00001F) | ((imm & 3) << 29) | \
                    (((imm >> 2) & 0x7FFFF) << 5)
            struct.pack_into("<I", buf, off, instr)
        elif t in (ARM64_RELOC_PAGEOFF12, ARM64_RELOC_GOT_LOAD_PAGEOFF12) and \
                r.r_length in (2, 3):
            if not r.r_extern and t == ARM64_RELOC_PAGEOFF12 and \
                    not apply_local:
                return  # old format: left for the runtime slide
            va, _ = target_va(r) if r.r_extern else (None, None)
            if va is None:
                sec = m.sections_flat[r.r_symbolnum - 1]
                va = kext.translate_va(sec.addr)
            if t == ARM64_RELOC_GOT_LOAD_PAGEOFF12:
                sym = m.symbols[r.r_symbolnum]
                if sym.name not in got_slots:
                    raise KcgenError(f"{kext.identifier}: "
                                     "GOT_LOAD_PAGEOFF12 for "
                                     f"{sym.name} has no __got slot")
                va = got_slots[sym.name]
            instr = struct.unpack_from("<I", buf, off)[0]
            # imm12 is the offset within the ADRP 4K page (mask 0xFFF,
            # not page-1). Scaled load/store forms encode
            # imm12 >> r_length ("scaled by r_length", reloc.h:32);
            # ADD-immediate forms (bits 28-24 == 10001, bit23 == 0) are
            # unscaled, whatever r_length the linker recorded.
            pageoff = (va + addend) & 0xFFF
            if (instr & 0x1F000000) == 0x11000000 and \
                    not (instr & 0x00800000):
                imm12 = pageoff
            else:
                imm12 = pageoff >> r.r_length
            struct.pack_into("<I", buf, off,
                             (instr & 0xFFC003FF) | ((imm12 & 0xFFF) << 10))
        elif t == ARM64_RELOC_POINTER_TO_GOT and r.r_length == 3:
            sym = m.symbols[r.r_symbolnum]
            if sym.name not in got_slots:
                raise KcgenError(f"{kext.identifier}: POINTER_TO_GOT for "
                                 f"{sym.name} has no __got slot")
            write64(buf, off, got_slots[sym.name] + addend)
            kaslr.append(new_loc_va)
        else:
            raise KcgenError(
                f"{kext.identifier}: unsupported reloc type {t} "
                f"(len {r.r_length}, pcrel {r.r_pcrel}) at {r.r_address:#x}; "
                "supported: UNSIGNED, BRANCH26, PAGE21/PAGEOFF12, "
                "GOT_LOAD_PAGE21/PAGEOFF12, POINTER_TO_GOT, "
                "SUBTRACTOR+UNSIGNED pairs")

    # External relocs first, then local; ADDEND/SUBTRACTOR pairs are
    # adjacent within their own list.
    i = 0
    ordered = ext_rel + loc_rel
    while i < len(ordered):
        r = ordered[i]
        if r.scattered:
            raise KcgenError(f"{kext.identifier}: scattered reloc at "
                             f"{r.r_address:#x} not supported")
        addend = 0
        if r.r_type == ARM64_RELOC_ADDEND:
            # Next reloc is the PAGE21/PAGEOFF12 carrying this addend value
            # in its r_address field (Mach-O convention).
            if i + 1 >= len(ordered):
                raise KcgenError(f"{kext.identifier}: trailing ADDEND reloc")
            nxt = ordered[i + 1]
            try:
                process(nxt, r.r_address, None)
            except _SkipReloc:
                pass
            i += 2
            continue
        if r.r_type == ARM64_RELOC_SUBTRACTOR:
            if i + 1 >= len(ordered):
                raise KcgenError(f"{kext.identifier}: trailing SUBTRACTOR")
            buf, off, _ = loc_of(r.r_address)
            # value = target1 - target2; target2 from following UNSIGNED.
            # We resolve by processing: SUBTRACTOR's own target minus the
            # pair's target. Pair processing writes target2; instead,
            # compute directly:
            nxt = ordered[i + 1]
            try:
                va1, _ = target_va(r) if r.r_extern else (None, None)
                if va1 is None:
                    sec = m.sections_flat[r.r_symbolnum - 1]
                    va1 = kext.translate_va(sec.addr)
                va2, _ = target_va(nxt) if nxt.r_extern else (None, None)
                if va2 is None:
                    sec = m.sections_flat[nxt.r_symbolnum - 1]
                    va2 = kext.translate_va(sec.addr)
            except _SkipReloc:
                i += 2
                continue
            write64(buf, off, read64(buf, off) + va1 - va2)
            i += 2
            continue
        try:
            process(r, addend, None)
        except _SkipReloc:
            pass
        i += 1
    kext.kaslr_offsets = kaslr
    return n_ext, len(loc_rel)


def _sext(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


def rewrite_pc_relative(kext, image):
    """Fix baked PC-relative references for the coalesced layout.

    These kext binaries carry only UNSIGNED relocs: ld resolved every
    intra-kext PC-relative reference (ADRP/ADR/B/LDR-literal/...) at
    the original base-0 segment layout, so the immediates assume the
    original segment distances. Splitting segments across the kc
    changes cross-segment distances, so an unrelocated ADRP in
    __TEXT_EXEC still encodes the old delta (e.g. pthread __start's
    ADRP to __DATA). Rewrite each such insn whose original target
    lands in this kext's own image and which no reloc entry covers
    (covered ones were already patched by apply_relocs); unencodable
    targets are a loud error, never a silent mislink.
    """
    m = kext.macho
    ext_rel, loc_rel = m.relocs()
    covered = {r.r_address for r in ext_rel + loc_rel
               if not r.scattered and r.r_type != ARM64_RELOC_ADDEND}
    fixed = 0
    for seg in m.segments:
        buf = image.get(seg.segname)
        if buf is None:
            continue
        for sec in seg.sections:
            # S_ATTR_PURE_INSTRUCTIONS; skip zerofill/data sections.
            if not (sec.flags & 0x80000000) or _is_zerofill(sec):
                continue
            for idx in range(sec.size // 4):
                va = sec.addr + idx * 4
                if va in covered:
                    continue
                off = (va - seg.vmaddr)
                if off + 4 > len(buf):
                    continue
                ins = struct.unpack_from("<I", buf, off)[0]
                typ = tgt = None
                if ins & 0x9F000000 == 0x90000000:
                    typ = "ADRP"
                    tgt = (va & ~0xFFF) + \
                        (_sext(((ins >> 5) & 0x7FFFF) << 2 |
                               ((ins >> 29) & 3), 21) << 12)
                elif ins & 0x9F000000 == 0x10000000:
                    typ = "ADR"
                    tgt = va + _sext(((ins >> 5) & 0x7FFFF) << 2 |
                                     ((ins >> 29) & 3), 21)
                elif ins & 0x7C000000 == 0x14000000:
                    typ = "B/BL"
                    tgt = va + (_sext(ins & 0x3FFFFFF, 26) << 2)
                elif (ins >> 24) & 0x3F in (0x18, 0x1C):
                    typ = "LDR-literal"
                    tgt = va + (_sext((ins >> 5) & 0x7FFFF, 19) << 2)
                elif ins & 0x7E000000 == 0x34000000:
                    typ = "CBZ/CBNZ"
                    tgt = va + (_sext((ins >> 5) & 0x7FFFF, 19) << 2)
                elif ins & 0x7E000000 == 0x36000000:
                    typ = "TBZ/TBNZ"
                    tgt = va + (_sext((ins >> 5) & 0x3FFF, 14) << 2)
                else:
                    continue
                if typ == "ADRP":
                    tseg = m.segment_for_va(tgt)
                    if tseg is None or not any(
                            s.size and s.addr < tgt + 0x1000 and
                            tgt < s.addr + s.size for s in tseg.sections):
                        continue
                elif m.section_for_va(tgt) is None:
                    continue
                new_pc = kext.translate_va(va)
                new_tgt = kext.translate_va(tgt)
                if typ == "ADRP":
                    if ((new_tgt & ~0xFFF) - (new_pc & ~0xFFF)) == \
                            ((tgt & ~0xFFF) - (va & ~0xFFF)):
                        continue
                    page_delta = ((new_tgt & ~0xFFF) -
                                  (new_pc & ~0xFFF)) >> 12
                    if not -(1 << 20) <= page_delta < (1 << 20):
                        raise KcgenError(
                            f"{kext.identifier}: PC-relative ADRP at "
                            f"{va:#x} out of range in coalesced layout")
                    imm = page_delta & 0x1FFFFF
                    # keep Rd (bits 4-0): mask must include 0x1F
                    new_ins = (ins & 0x9F00001F) | ((imm & 3) << 29) | \
                        (((imm >> 2) & 0x7FFFF) << 5)
                elif typ in ("B/BL",):
                    diff = new_tgt - new_pc
                    if diff % 4 or abs(diff) >= (128 << 20):
                        raise KcgenError(
                            f"{kext.identifier}: PC-relative {typ} at "
                            f"{va:#x} out of range in coalesced layout")
                    new_ins = (ins & 0xFC000000) | \
                        (((diff >> 2) & 0x3FFFFFF))
                elif typ == "TBZ/TBNZ":
                    diff = new_tgt - new_pc
                    if diff % 4 or abs(diff) >= (1 << 16):
                        raise KcgenError(
                            f"{kext.identifier}: PC-relative {typ} at "
                            f"{va:#x} out of range in coalesced layout "
                            f"(target {tgt:#x} -> {new_tgt:#x})")
                    new_ins = (ins & 0xFFF8001F) | \
                        (((diff >> 2) & 0x3FFF) << 5)
                else:  # ADR / LDR-literal / CBZ: imm21 or imm19, +-1MB
                    diff = new_tgt - new_pc
                    if diff % 4 or abs(diff) >= (1 << 20):
                        raise KcgenError(
                            f"{kext.identifier}: PC-relative {typ} at "
                            f"{va:#x} out of range in coalesced layout "
                            f"(target {tgt:#x} -> {new_tgt:#x})")
                    if typ == "ADR":
                        imm = diff & 0x1FFFFF
                        new_ins = (ins & 0x9F00001F) | \
                            ((imm & 3) << 29) | \
                            (((imm >> 2) & 0x7FFFF) << 5)
                    else:
                        new_ins = (ins & 0xFF80001F) | \
                            (((diff >> 2) & 0x7FFFF) << 5)
                if new_ins != ins:
                    struct.pack_into("<I", buf, off, new_ins)
                    fixed += 1
    kext.pc_relocs_fixed = fixed
    return fixed


def rewrite_kext_header(kext, image, zero_ext_relocs=True,
                        zero_loc_relocs=False, translate_symtab=False):
    """Patch vmaddr/addr in the __TEXT copy and dysymtab/symtab in LINKEDIT."""
    m = kext.macho
    text_buf = image["__TEXT"]
    # text_buf holds __TEXT's file bytes starting at its fileoff (0 for
    # kext bundles); header offsets in it are cmd_off - fileoff.
    hdr_base = m.seg_by_name["__TEXT"].fileoff
    for seg in m.segments:
        new_vmaddr = kext.seg_new_vmaddr[seg.segname]
        struct.pack_into("<Q", text_buf, seg.cmd_off - hdr_base + 24,
                         new_vmaddr)
        for sec in seg.sections:
            if sec.size or sec.addr:
                struct.pack_into("<Q", text_buf,
                                 sec.cmd_off - hdr_base + 32,
                                 kext.translate_va(sec.addr)
                                 if sec.addr else sec.addr)
    if m.dysymtab_cmd and "__LINKEDIT" in image:
        for cmd, off, _cs in m.cmd_offsets:
            if cmd == LC_DYSYMTAB:
                base = off - hdr_base + 8 + 14 * 4  # extreloff field idx14
                if zero_ext_relocs:
                    struct.pack_into("<I", text_buf, base, 0)
                    struct.pack_into("<I", text_buf, base + 4, 0)
                if zero_loc_relocs:
                    struct.pack_into("<I", text_buf, base + 8, 0)
                    struct.pack_into("<I", text_buf, base + 12, 0)
                break
    if translate_symtab and m.symtab_cmd and "__LINKEDIT" in image:
        link = image["__LINKEDIT"]
        symoff, nsyms, _stroff, _strsize = m.symtab_cmd
        lseg = m.seg_by_name["__LINKEDIT"]
        base_off = symoff - lseg.fileoff
        for idx, sym in enumerate(m.symbols):
            if sym.defined and sym.n_sect:
                try:
                    new_va = kext.symbol_new_va(sym)
                except Exception:
                    continue
                struct.pack_into("<Q", link, base_off + idx * 16 + 8, new_va)


def patch_kmod_info(kext, image, size, hdr_size):
    m = kext.macho
    sym = m.symbol_by_name("_kmod_info")
    if sym is None:
        raise KcgenError(f"{kext.identifier}: no _kmod_info symbol")
    seg = m.segment_for_va(sym.n_value)
    buf = image[seg.segname]
    off = sym.n_value - seg.vmaddr  # image[seg] indexes by VA - vmaddr
    start_sym = m.symbol_by_name("_start")
    stop_sym = m.symbol_by_name("_stop")
    struct.pack_into("<Q", buf, off + KMOD_NEXT, 0)
    struct.pack_into("<I", buf, off + KMOD_REFERENCE_LIST, 0)  # low half
    struct.pack_into("<I", buf, off + KMOD_REFERENCE_LIST + 4, 0)
    struct.pack_into("<Q", buf, off + KMOD_ADDRESS, kext.load_addr)
    struct.pack_into("<Q", buf, off + KMOD_SIZE, size)
    struct.pack_into("<Q", buf, off + KMOD_HDR_SIZE, hdr_size)
    if start_sym is not None:
        struct.pack_into("<Q", buf, off + KMOD_START,
                         kext.symbol_new_va(start_sym))
    if stop_sym is not None:
        struct.pack_into("<Q", buf, off + KMOD_STOP,
                         kext.symbol_new_va(stop_sym))
    kext.kmod_info_va = kext.translate_va(sym.n_value)
    return kext.kmod_info_va


def segment_content(macho, segname):
    seg = macho.seg_by_name[segname]
    return bytearray(macho.data[seg.fileoff:seg.fileoff + seg.filesize])


def build_coalesced(kexts, kernel, page, prelink_text_va_default):
    """Layout + link coalesced segments. Returns dict kc-seg -> bytes."""
    # sizes first
    per_kext = {}
    for k in kexts:
        sizes = {}
        for seg in k.macho.segments:
            # Reserve vmsize, not just filesize: zerofill (__bss) tails
            # occupy VA space the next kext's chunk must not overlap.
            span = max(seg.filesize, seg.vmsize)
            sizes[seg.segname] = align_up(span, page) if span else 0
        per_kext[k.identifier] = sizes

    # VA assignment in kernel text order.  __PLK_DATA_CONST goes last:
    # arm_vm_prot_init gap-fills RWNX from its end up to __TEXT, which
    # would clobber __PLK_TEXT_EXEC if DATA_CONST came first
    # (cycle150b instruction-fetch abort in the first kext start).
    order = ["__PRELINK_TEXT", "__PLK_TEXT_EXEC", "__PLK_DATA_CONST"]
    kc_va = {}
    cursor = prelink_text_va_default
    for kcseg in order:
        kc_va[kcseg] = cursor
        for k in kexts:
            segname = [s for s, v in SEG_TO_KC_COALESCED.items()
                       if v == kcseg][0]
            k.seg_new_vmaddr[segname] = cursor
            cursor += per_kext[k.identifier].get(segname, 0)
        cursor = align_up(cursor, page)
    prelink_end = cursor
    if kernel is not None:
        ktext = kernel.seg_by_name.get("__TEXT")
        if ktext is not None and prelink_end > ktext.vmaddr:
            raise KcgenError(
                f"coalesced prelink segments end at {prelink_end:#x}, past "
                f"kernel __TEXT {ktext.vmaddr:#x} (reserved range is "
                "48MB, MakeInc.def LDFLAGS_KERNEL_GENARM64)")
    # after-kernel segments
    kext_data_va = align_up(kernel_end_va(kernel), page) \
        if kernel is not None else align_up(cursor, page)
    cursor2 = kext_data_va
    for kcseg in ["__PRELINK_DATA", "__PLK_LINKEDIT"]:
        kc_va[kcseg] = cursor2
        for k in kexts:
            segname = [s for s, v in SEG_TO_KC_COALESCED.items()
                       if v == kcseg][0]
            k.seg_new_vmaddr[segname] = cursor2
            cursor2 += per_kext[k.identifier].get(segname, 0)
        cursor2 = align_up(cursor2, page)
    kc_va["__PRELINK_INFO"] = cursor2
    kc_sizes = {}
    for kcseg in ["__PRELINK_TEXT", "__PLK_DATA_CONST", "__PLK_TEXT_EXEC",
                  "__PRELINK_DATA", "__PLK_LINKEDIT"]:
        segname = [s for s, v in SEG_TO_KC_COALESCED.items()
                   if v == kcseg][0]
        kc_sizes[kcseg] = sum(per_kext[k.identifier].get(segname, 0)
                              for k in kexts)
    return kc_va, kc_sizes, per_kext


def kernel_end_va(kernel):
    if kernel is None:
        return DEFAULT_KERNEL_TEXT_VA
    exclude = set(KC_SEGMENTS) | {"__PLK_LLVM_COV"}
    ends = [s.vmaddr + s.vmsize for s in kernel.segments
            if s.segname not in exclude and s.vmaddr]
    return max(ends) if ends else DEFAULT_KERNEL_TEXT_VA


def build_old(kexts, kernel, page, prelink_text_va_default):
    kc_va = {"__PRELINK_TEXT": prelink_text_va_default}
    cursor = prelink_text_va_default
    for k in kexts:
        end = max((s.vmaddr + s.vmsize for s in k.macho.segments), default=0)
        size = align_up(max(end, k.macho.data.__len__()), page)
        k.load_addr = cursor
        for seg in k.macho.segments:
            k.seg_new_vmaddr[seg.segname] = cursor + seg.vmaddr
        k.exec_size = size
        cursor += size
    if kernel is not None:
        ktext = kernel.seg_by_name.get("__TEXT")
        if ktext is not None and cursor > ktext.vmaddr:
            raise KcgenError(f"old-format prelink ends at {cursor:#x}, past "
                             f"kernel __TEXT {ktext.vmaddr:#x}")
    kc_va["__PRELINK_DATA"] = align_up(kernel_end_va(kernel), page) \
        if kernel is not None else cursor
    kc_va["__PLK_DATA_CONST"] = kc_va["__PLK_TEXT_EXEC"] = 0
    kc_va["__PLK_LINKEDIT"] = kc_va["__PRELINK_DATA"]
    kc_va["__PRELINK_INFO"] = align_up(
        (kc_va["__PLK_LINKEDIT"] if kernel is not None else cursor), page)
    return kc_va


def build_kernelcache(kernel_path, kext_bundles, fmt, page,
                      export_paths, allow_unresolved_kernel=False,
                      library_bundles=()):
    kernel = MachO(kernel_path) if kernel_path else None
    if kernel is not None and kernel.filetype not in (2, 6, 8, 9, 10, 11):
        pass  # MH_EXECUTE=2, MH_FILESET=12 etc: accept anything Mach-O arm64
    kexts = [Kext(b) for b in kext_bundles]
    order, by_id = topo_sort(kexts)
    # Every OSBundleLibraries entry must resolve inside the kc (real
    # kext or selected pseudo record, version-compatible); the kernel
    # refuses to load the dependent otherwise.
    library_records = load_library_records(library_bundles)
    selected_libraries, lib_failures = check_library_dependencies(
        order, library_records)
    if lib_failures:
        raise KcgenError(
            "unsatisfied library kext dependencies:\n" +
            "\n".join(f"  {f}" for f in lib_failures))
    for rec in selected_libraries:
        rec.required_by.sort()
    kernel_export_names = read_export_lists(export_paths) \
        if export_paths else set()
    kernel_symbols = {}
    if kernel is not None:
        for name, sym in kernel.defined_globals().items():
            if sym.is_abs:
                kernel_symbols[name] = sym.n_value
            elif sym.n_sect:
                sec = kernel.sections_flat[sym.n_sect - 1]
                kernel_symbols[name] = sym.n_value
    resolver = Resolver(order, by_id, kernel_symbols, kernel_export_names,
                        strict=False)

    prelink_text_va = DEFAULT_PRELINK_TEXT_VA
    if kernel is not None and "__PRELINK_TEXT" in kernel.seg_by_name:
        kv = kernel.seg_by_name["__PRELINK_TEXT"].vmaddr
        if kv:
            prelink_text_va = kv

    if fmt == "coalesced":
        kc_va, kc_sizes, _per = build_coalesced(order, kernel, page,
                                                prelink_text_va)
        kc_data = {name: bytearray() for name in KC_SEGMENTS}
        kaslr_all = []
        for k in order:
            image = {}
            for seg in k.macho.segments:
                image[seg.segname] = segment_content(k.macho, seg.segname)
                # pad chunk to page in its kc segment
                want = align_up(len(image[seg.segname]), page) \
                    if image[seg.segname] else 0
                image[seg.segname].extend(b"\0" * (want - len(image[seg.segname])))
            for segname, buf in image.items():
                kcseg = SEG_TO_KC_COALESCED.get(segname)
                if kcseg:
                    while len(kc_data[kcseg]) < \
                            (k.seg_new_vmaddr[segname] - kc_va[kcseg]):
                        kc_data[kcseg].append(0)
                    kc_data[kcseg].extend(buf)
            k.load_addr = k.seg_new_vmaddr["__TEXT"]
            k.exec_size = k.macho.hdr_size
            n_ext, _ = apply_relocs(
                k, resolver, image, apply_local=True, page=page,
                tolerant_unresolved=allow_unresolved_kernel)
            rewrite_pc_relative(k, image)
            rewrite_kext_header(k, image, zero_ext_relocs=True,
                                zero_loc_relocs=True, translate_symtab=True)
            patch_kmod_info(k, image, size=k.macho.hdr_size,
                            hdr_size=k.macho.hdr_size)
            # re-copy patched chunks (apply_relocs mutated image buffers;
            # header/kmod patches touched image too, so refresh kc_data)
            for segname, buf in image.items():
                kcseg = SEG_TO_KC_COALESCED.get(segname)
                if kcseg:
                    start = k.seg_new_vmaddr[segname] - kc_va[kcseg]
                    kc_data[kcseg][start:start + len(buf)] = buf
            for off in k.kaslr_offsets:
                kaslr_all.append(off - prelink_text_va)
        resolver.check_done_strict(allow_unresolved_kernel)
        kc_sizes["__PRELINK_INFO"] = 0  # filled after plist build
        info_plist = build_prelink_info(order, kc_va, page,
                                        kaslr_offsets=sorted(set(kaslr_all)),
                                        exec_size_fn=lambda k: k.exec_size,
                                        library_records=selected_libraries)
        kc_data["__PRELINK_INFO"] = bytearray(info_plist)
        kc_sizes["__PRELINK_INFO"] = len(info_plist)
        return kernel, order, kc_va, kc_sizes, kc_data, resolver, \
            selected_libraries
    else:
        kc_va = build_old(order, kernel, page, prelink_text_va)
        text = bytearray()
        for k in order:
            image = {seg.segname: segment_content(k.macho, seg.segname)
                     for seg in k.macho.segments}
            # One flat buffer in the original file layout. Relocs are
            # applied to per-segment copies first, then spliced back at
            # each segment's fileoff (file layout, not VA layout).
            flat = bytearray(k.macho.data[:max(
                (s.fileoff + s.filesize for s in k.macho.segments),
                default=0)])
            n_ext, _ = apply_relocs(
                k, resolver, image, apply_local=False, page=page,
                tolerant_unresolved=allow_unresolved_kernel)
            for segname, buf in image.items():
                seg = k.macho.seg_by_name[segname]
                flat[seg.fileoff:seg.fileoff + len(buf)] = buf
            # patch header fields directly in flat (offsets are file offsets)
            for seg in k.macho.segments:
                struct.pack_into("<Q", flat, seg.cmd_off + 24,
                                 k.seg_new_vmaddr[seg.segname])
                for sec in seg.sections:
                    if sec.addr:
                        struct.pack_into("<Q", flat, sec.cmd_off + 32,
                                         k.translate_va(sec.addr))
            if k.macho.dysymtab_cmd:
                for cmd, off, _cs in k.macho.cmd_offsets:
                    if cmd == LC_DYSYMTAB:
                        struct.pack_into("<I", flat, off + 8 + 14 * 4, 0)
                        struct.pack_into("<I", flat, off + 8 + 15 * 4, 0)
                        break
            kinfo_va = k.macho.symbol_by_name("_kmod_info").n_value
            kseg = k.macho.segment_for_va(kinfo_va)
            # flat is file-layout: VA -> fileoff via its segment, not VA.
            kinfo_off = kseg.fileoff + (kinfo_va - kseg.vmaddr)
            struct.pack_into("<Q", flat, kinfo_off + KMOD_ADDRESS,
                             k.load_addr)
            struct.pack_into("<Q", flat, kinfo_off + KMOD_SIZE, k.exec_size)
            struct.pack_into("<Q", flat, kinfo_off + KMOD_HDR_SIZE,
                             k.macho.hdr_size)
            st = k.macho.symbol_by_name("_start")
            sp = k.macho.symbol_by_name("_stop")
            if st is not None:
                struct.pack_into("<Q", flat, kinfo_off + KMOD_START,
                                 k.symbol_new_va(st))
            if sp is not None:
                struct.pack_into("<Q", flat, kinfo_off + KMOD_STOP,
                                 k.symbol_new_va(sp))
            k.kmod_info_va = k.translate_va(kinfo_va)
            text.extend(flat)
            text.extend(b"\0" * (k.exec_size - len(flat)))
        resolver.check_done_strict(allow_unresolved_kernel)
        kc_sizes = {"__PRELINK_TEXT": len(text), "__PLK_DATA_CONST": 0,
                    "__PLK_TEXT_EXEC": 0, "__PRELINK_DATA": 0,
                    "__PLK_LINKEDIT": 0, "__PRELINK_INFO": 0}
        kc_data = {name: bytearray() for name in KC_SEGMENTS}
        kc_data["__PRELINK_TEXT"] = text
        info_plist = build_prelink_info(order, kc_va, page,
                                        kaslr_offsets=None,
                                        exec_size_fn=lambda k: k.exec_size,
                                        library_records=selected_libraries)
        kc_data["__PRELINK_INFO"] = bytearray(info_plist)
        kc_sizes["__PRELINK_INFO"] = len(info_plist)
        return kernel, order, kc_va, kc_sizes, kc_data, resolver, \
            selected_libraries


def build_prelink_info(kexts, kc_va, page, kaslr_offsets, exec_size_fn,
                       library_records=()):
    # Library/pseudo records first (dependency order), no executable keys.
    entries = [rec.prelink_entry() for rec in library_records]
    for k in kexts:
        entry = dict(k.info)
        entry["_PrelinkBundlePath"] = str(k.bundle)
        entry["_PrelinkExecutableRelativePath"] = k.exec_relpath
        entry["_PrelinkExecutableLoadAddr"] = k.load_addr
        entry["_PrelinkExecutableSize"] = exec_size_fn(k)
        entry["_PrelinkKmodInfo"] = k.kmod_info_va
        entries.append(entry)
    top = {"_PrelinkInfoDictionary": entries}
    if kaslr_offsets is not None:
        blob = struct.pack("<I", len(kaslr_offsets)) + b"".join(
            struct.pack("<I", o & 0xFFFFFFFF) for o in kaslr_offsets)
        top["_PrelinkLinkKASLROffsets"] = blob
    return plistlib.dumps(top, fmt=plistlib.FMT_XML, sort_keys=True) + b"\0"


def emit_kernelcache(kernel, kc_va, kc_sizes, kc_data, out_path, page):
    if kernel is None:
        raise KcgenError("kernel Mach-O required for kernelcache output; "
                         "use --check mode with --kernel-exports instead")
    data = bytearray(kernel.data)
    # append segment payloads at EOF (page aligned in file)
    file_cursor = align_up(len(data), page)
    data.extend(b"\0" * (file_cursor - len(data)))
    for name in KC_SEGMENTS:
        seg = kernel.seg_by_name.get(name)
        if seg is None:
            raise KcgenError(
                f"kernel has no {name} segment; relink the kernel with "
                "LDFLAGS_KERNEL_GENARM64 (makedefs/MakeInc.def) which "
                "reserves the __PRELINK_*/__PLK_* segments")
        payload = bytes(kc_data.get(name, b""))
        struct.pack_into("<Q", data, seg.cmd_off + 24, kc_va[name])
        struct.pack_into("<Q", data, seg.cmd_off + 32,
                         align_up(len(payload), page))
        struct.pack_into("<Q", data, seg.cmd_off + 40, file_cursor)
        struct.pack_into("<Q", data, seg.cmd_off + 48, len(payload))
        if name == "__PLK_TEXT_EXEC":
            # Placeholder inherits rw- (no -segprot for it in
            # MakeInc.def); kext __TEXT_EXEC segments are r-x (5).
            struct.pack_into("<II", data, seg.cmd_off + 56, 5, 5)
        if not seg.sections:
            raise KcgenError(f"kernel segment {name} has no sections")
        sec = seg.sections[0]
        struct.pack_into("<Q", data, sec.cmd_off + 32, kc_va[name])
        struct.pack_into("<Q", data, sec.cmd_off + 40, len(payload))
        struct.pack_into("<I", data, sec.cmd_off + 48, file_cursor)
        if len(payload):
            data.extend(payload)
            pad = align_up(len(data), page) - len(data)
            data.extend(b"\0" * pad)
            file_cursor = len(data)
    Path(out_path).write_bytes(bytes(data))
    return len(data)


def check_only(kext_bundles, export_paths, fmt, page, library_bundles=()):
    """Validate resolvability/order without a kernel binary.

    Kernel-export names get synthetic VAs in the kernel-text range so
    relocations (incl. BRANCH26/PAGE21 range checks against the prelink
    range) can actually be applied; only names in neither the exports
    lists, the kext set, nor a real kernel count as unresolved.
    """
    names = read_export_lists(export_paths) if export_paths else set()
    kexts = [Kext(b) for b in kext_bundles]
    order, by_id = topo_sort(kexts)
    _sel, lib_failures = check_library_dependencies(
        order, load_library_records(library_bundles))
    if lib_failures:
        raise KcgenError(
            "unsatisfied library kext dependencies:\n" +
            "\n".join(f"  {f}" for f in lib_failures))
    # layout with default VAs so symbol_new_va works per-kext
    if fmt == "coalesced":
        build_coalesced(order, None, page, DEFAULT_PRELINK_TEXT_VA)
    else:
        build_old(order, None, page, DEFAULT_PRELINK_TEXT_VA)
    # 16-byte spacing keeps every synthetic VA within BRANCH26 range
    # of the prelink range (kernel text is 48MB above it).
    kernel_symbols = {name: DEFAULT_KERNEL_TEXT_VA + i * 0x10
                      for i, name in enumerate(sorted(names))}
    resolver = Resolver(order, by_id, kernel_symbols, names, strict=False)
    for k in order:
        image = {seg.segname: segment_content(k.macho, seg.segname)
                 for seg in k.macho.segments}
        k.load_addr = k.seg_new_vmaddr.get("__TEXT", k.macho.segments[0]
                                           .vmaddr if k.macho.segments
                                           else 0)
        sym = k.macho.symbol_by_name("_kmod_info")
        k.kmod_info_va = k.translate_va(sym.n_value) if sym else 0
        apply_relocs(k, resolver, image,
                     apply_local=(fmt == "coalesced"), page=page,
                     tolerant_unresolved=True)
        if fmt == "coalesced":
            rewrite_pc_relative(k, image)
    bad = {kid: set(syms) for kid, syms in resolver.unresolved.items()
           if syms}
    lines = []
    for k in order:
        lines.append(f"ok {k.identifier} load={k.load_addr:#x} "
                     f"kmod_info={k.kmod_info_va:#x}")
    if bad:
        for kid in sorted(bad):
            lines.append(f"UNRESOLVED {kid}: " +
                         ", ".join(sorted(bad[kid])[:20]))
    return lines, bad, order, resolver


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Portable arm64 kernelcache builder (kcgen).")
    ap.add_argument("--kernel", help="arm64 XNU kernel Mach-O")
    ap.add_argument("--out", help="output kernelcache path")
    ap.add_argument("--kext", action="append", default=[],
                    help="kext bundle path (repeatable)")
    ap.add_argument("--kext-dir", action="append", default=[],
                    help="directory scanned for *.kext (repeatable)")
    ap.add_argument("--library-kext", action="append", default=[],
                    help="library/pseudo-kext bundle or System.kext "
                         "(repeatable); default: System.kext/PlugIns under "
                         "each --kext-dir plus the kernel-relative "
                         "Extensions/System.kext")
    ap.add_argument("--format", choices=["coalesced", "old"],
                    default="coalesced")
    ap.add_argument("--page-size", type=lambda s: int(s, 0), default=PAGE,
                    help="segment/page alignment (default 0x4000)")
    ap.add_argument("--kernel-exports", action="append", default=[],
                    help="*.arm64.exports file listing kernel symbols "
                         "(check mode, or supplement a stripped kernel)")
    ap.add_argument("--check", action="store_true",
                    help="validate only: topo order + every undefined "
                         "symbol resolves to kernel exports or a kext")
    ap.add_argument("--allow-unresolved-kernel", action="store_true",
                    help="link kernel-list symbols as 0 (check/test only)")
    ap.add_argument("--manifest", help="write JSON manifest to this path")
    args = ap.parse_args(argv)

    real_paths = [p for p in args.kext if not _is_library_bundle(p)]
    bundles = discover_kexts(real_paths, args.kext_dir)
    if not bundles:
        ap.error("no kext bundles given (--kext/--kext-dir)")
    library_paths = discover_library_bundles(
        list(args.library_kext) +
        [p for p in args.kext if _is_library_bundle(p)],
        args.kext_dir, args.kernel)
    page = args.page_size
    try:
        if args.check:
            lines, bad, order, resolver = check_only(
                bundles, args.kernel_exports, args.format, page,
                library_bundles=library_paths)
            for ln in lines:
                print(ln)
            if bad:
                print("CHECK FAIL: unresolved symbols remain", file=sys.stderr)
                return 1
            sel, _f = check_library_dependencies(
                order, load_library_records(library_paths))
            print(f"CHECK PASS: {len(order)} kexts, all undefined symbols "
                  f"resolve; {len(sel)} library kexts satisfied")
            if args.manifest:
                write_manifest(args.manifest, order, resolver, args.format,
                               kc_va=None, kernel=None,
                               library_records=sel)
            return 0
        if not args.out:
            ap.error("--out is required unless --check")
        if not args.kernel:
            ap.error("--kernel is required unless --check "
                     "(use --check with --kernel-exports before A1 links)")
        kernel, order, kc_va, kc_sizes, kc_data, resolver, libraries = \
            build_kernelcache(args.kernel, bundles, args.format, page,
                              args.kernel_exports,
                              allow_unresolved_kernel=
                              args.allow_unresolved_kernel,
                              library_bundles=library_paths)
        n = emit_kernelcache(kernel, kc_va, kc_sizes, kc_data, args.out, page)
        print(f"kcgen: wrote {args.out} ({n} bytes, {args.format}, "
              f"{len(order)} kexts, {len(libraries)} library kexts)")
        for k in order:
            print(f"  {k.identifier} load={k.load_addr:#x} "
                  f"size={k.exec_size:#x} kmod_info={k.kmod_info_va:#x}")
        for rec in libraries:
            print(f"  {rec.identifier} (library, "
                  f"v{rec.info.get('CFBundleVersion')}) "
                  f"bundle={rec.bundle}")
        if args.manifest:
            write_manifest(args.manifest, order, resolver, args.format,
                           kc_va=kc_va, kernel=args.kernel,
                           library_records=libraries)
        return 0
    except KcgenError as e:
        print(f"kcgen: error: {e}", file=sys.stderr)
        return 1



def write_manifest(path, order, resolver, fmt, kc_va, kernel,
                   library_records=()):
    man = {
        "format": fmt,
        "kernel": kernel,
        "segments": kc_va,
        "kexts": [
            {"id": k.identifier, "bundle": str(k.bundle),
             "load_addr": k.load_addr, "exec_size": k.exec_size,
             "kmod_info": k.kmod_info_va,
             "pc_relocs_fixed": getattr(k, "pc_relocs_fixed", 0),
             "kaslr_relocs": len(k.kaslr_offsets)}
            for k in order],
        "library_kexts": [
            {"id": r.identifier, "bundle": str(r.bundle),
             "version": r.info.get("CFBundleVersion"),
             "compatible_version": r.info.get("OSBundleCompatibleVersion"),
             "required_by": sorted(r.required_by)}
            for r in library_records],
        "unresolved": {kid: sorted(v)
                       for kid, v in resolver.unresolved.items()},
    }
    Path(path).write_text(json.dumps(man, indent=1, default=lambda o:
                                     int(o) if isinstance(o, int) else str(o)))


if __name__ == "__main__":
    sys.exit(main())
