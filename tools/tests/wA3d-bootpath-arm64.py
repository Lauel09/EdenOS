#!/usr/bin/env python3
"""A3d: arm64 userland boot-path dependency closure (launchd->getty->login->sh).

For a sysroot (or mounted image) rootfs and one expected architecture,
walk every Mach-O the boot path runs -- the explicit core set
(launchd, launchctl, getty, login, sh, fsck_hfs, mount, dyld, names in
LaunchDaemons/LaunchAgents plists, /etc/rc* files if any) -- following
LC_LOAD_DYLIB/LC_LOAD_WEAK_DYLIB/LC_REEXPORT_DYLIB/LC_LOAD_UPWARD_DYLIB
and LC_RPATH (@rpath/@loader_path/@executable_path expanded).  Every
loaded dylib must exist in the root with the expected arch slice, and
every bind/lazy-bind import of every closure Mach-O must be exported
(--exports-trie, the dyld view, incl. re-exports) by some loaded dylib
or by dyld itself.  Weak binds and symtab-only undefineds with no bind
op (dead references dyld never resolves) are reported, not failed.

Also verifies: executables' LC_LOAD_DYLINKER equals the kernel's
DEFAULT_DYLD_PATH (/usr/lib/dyld, Kernel/xnu/bsd/kern/mach_loader.c),
LC_MAIN/LC_UNIXTHREAD entry present, dyld's own LC_ID_DYLINKER/entry;
LaunchDaemon plist programs exist; /etc files (ttys, master.passwd,
pwd.db, pam.d/login) are present or consistently absent vs the
reference root (x86_64 sysroot).  Files mkimage stage_minimal_root
adds from BSD/etc (master.passwd, passwd, ...) are expected absent
in a bare sysroot and present in an image root.

Usage:
  wA3d-bootpath-arm64.py --root ../build/sysroot-arm64 --arch arm64 \
      [--ref-root ../build/sysroot] [--kind sysroot|image]
Exit: 0 = no FAIL, 1 = FAILs, 2 = prerequisites missing.
"""
import argparse
import os
import plistlib
import re
import struct
import subprocess
import sys

# mach-o/loader.h (Kernel/xnu/EXTERNAL_HEADERS/mach-o/loader.h:260-324)
LC_SYMTAB = 0x2
LC_UNIXTHREAD = 0x5
LC_LOAD_DYLIB = 0xC
LC_ID_DYLIB = 0xD
LC_LOAD_DYLINKER = 0xE
LC_ID_DYLINKER = 0xF
LC_LOAD_WEAK_DYLIB = 0x18 | 0x80000000
LC_RPATH = 0x1C | 0x80000000
LC_REEXPORT_DYLIB = 0x1F | 0x80000000
LC_LOAD_UPWARD_DYLIB = 0x23 | 0x80000000
LC_MAIN = 0x28 | 0x80000000
MH_MAGIC = 0xFEEDFACE
MH_MAGIC_64 = 0xFEEDFACF
MH_EXECUTE = 0x2
MH_DYLIB = 0x6
MH_DYLINKER = 0x7
CPU_TYPE_X86_64 = 0x01000007
CPU_TYPE_ARM64 = 0x0100000C
N_WEAK_REF = 0x0040

CORE_BOOT = [
    "sbin/launchd", "bin/launchctl", "usr/libexec/getty", "usr/bin/login",
    "bin/sh", "sbin/fsck_hfs", "sbin/mount", "usr/lib/dyld",
]
EXTRA_BOOT = [
    "bin/zsh", "usr/bin/false", "sbin/fsck", "sbin/mount_hfs",
    "sbin/newfs_hfs", "sbin/dmesg", "sbin/reboot", "sbin/shutdown",
    "sbin/halt", "sbin/poweroff", "usr/libexec/path_helper",
    "usr/libexec/ravyn-loadagents",
]
# tools/mkimage.sh stage_minimal_root copies these from BSD/etc.
MKIMAGE_ETC = ["passwd", "group", "master.passwd", "shells", "profile",
               "zprofile", "zshrc", "hosts"]
PLIST_DIRS = ["System/Library/LaunchDaemons", "System/Library/LaunchAgents",
              "Library/LaunchDaemons", "Library/LaunchAgents"]


def arch_name(cputype, subtype):
    if cputype == CPU_TYPE_ARM64:
        return "arm64e" if subtype == 2 else "arm64"
    if cputype == CPU_TYPE_X86_64:
        return "x86_64"
    if cputype == 7:
        return "x86"
    if cputype == 12:
        return "arm"
    return "cpu%d" % cputype


class Slice:
    def __init__(self):
        self.arch = None
        self.filetype = 0
        self.loads = []          # (kind, name, compat, current) kind in load/weak/reexport/upward
        self.id_dylib = None     # (name, compat, current)
        self.rpaths = []
        self.dylinker_load = None
        self.dylinker_id = None
        self.has_main = False
        self.has_unixthread = False
        self.symtab_undef = {}   # name -> weak_ref bool


class Image:
    def __init__(self, path):
        self.path = path
        self.is_script = False
        self.script_interp = None
        self.archs = []
        self.slices = {}         # arch -> Slice
        self.error = None
        with open(path, "rb") as f:
            data = f.read()
        if data[:2] == b"#!":
            self.is_script = True
            first = data.split(b"\n", 1)[0].decode("utf-8", "replace")
            toks = first[2:].strip().split()
            self.script_interp = toks[0] if toks else None
            return
        self._parse(data)

    def _parse(self, data):
        if len(data) < 4:
            self.error = "short file"
            return
        magic_be = struct.unpack(">I", data[:4])[0]
        magic_le = struct.unpack("<I", data[:4])[0]
        if magic_be in (0xCAFEBABE, 0xCAFEBABF):      # fat, BE headers
            is64 = magic_be == 0xCAFEBABF
            n = struct.unpack(">I", data[4:8])[0]
            off = 8
            for _ in range(n):
                if is64:
                    ct, cs, o, sz, _al = struct.unpack(">IIQQI", data[off:off + 32])
                    off += 32
                else:
                    ct, cs, o, sz, _al = struct.unpack(">IIIII", data[off:off + 20])
                    off += 20
                sl = self._parse_slice(data, o, sz)
                if sl is not None:
                    self.archs.append(sl.arch)
                    self.slices[sl.arch] = sl
            return
        sl = self._parse_slice(data, 0, len(data))
        if sl is not None:
            self.archs.append(sl.arch)
            self.slices[sl.arch] = sl
        else:
            self.error = "not a Mach-O"

    def _parse_slice(self, data, base, _size):
        magic_le = struct.unpack("<I", data[base:base + 4])[0] if len(data) >= base + 4 else 0
        magic_be = struct.unpack(">I", data[base:base + 4])[0] if len(data) >= base + 4 else 0
        if magic_le in (MH_MAGIC, MH_MAGIC_64):
            e = "<"
            magic = magic_le
        elif magic_be in (MH_MAGIC, MH_MAGIC_64):
            e = ">"
            magic = magic_be
        else:
            return None
        is64 = magic == MH_MAGIC_64
        hdr = 32 if is64 else 28
        if len(data) < base + hdr:
            return None
        if is64:
            (_magic, cputype, subtype, filetype, ncmds, _sz, _flags,
             _reserved) = struct.unpack(e + "IiiIIIII", data[base:base + 32])
        else:
            (_magic, cputype, subtype, filetype, ncmds, _sz,
             _flags) = struct.unpack(e + "IiiIIII", data[base:base + 28])
        sl = Slice()
        sl.arch = arch_name(cputype & 0xFFFFFFFF, subtype)
        sl.filetype = filetype
        p = base + hdr
        symtab = None
        for _ in range(ncmds):
            if p + 8 > base + _size:
                break
            cmd, cmdsize = struct.unpack(e + "II", data[p:p + 8])
            if cmdsize < 8:
                break
            body = data[p:p + cmdsize]

            def cstr(off32):
                if off32 >= len(body):
                    return ""
                end = body.find(b"\x00", off32)
                if end < 0:
                    end = len(body)
                return body[off32:end].decode("utf-8", "surrogateescape")

            if cmd in (LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB,
                       LC_LOAD_UPWARD_DYLIB, LC_ID_DYLIB):
                name_off, _ts, cur, compat = struct.unpack(e + "IIII", body[8:24])
                name = cstr(name_off)
                kind = {LC_LOAD_WEAK_DYLIB: "weak",
                        LC_REEXPORT_DYLIB: "reexport",
                        LC_LOAD_UPWARD_DYLIB: "upward"}.get(cmd, "load")
                if cmd == LC_ID_DYLIB:
                    sl.id_dylib = (name, compat, cur)
                else:
                    sl.loads.append((kind, name, compat, cur))
            elif cmd == LC_RPATH:
                (name_off,) = struct.unpack(e + "I", body[8:12])
                sl.rpaths.append(cstr(name_off))
            elif cmd in (LC_LOAD_DYLINKER, LC_ID_DYLINKER):
                (name_off,) = struct.unpack(e + "I", body[8:12])
                if cmd == LC_LOAD_DYLINKER:
                    sl.dylinker_load = cstr(name_off)
                else:
                    sl.dylinker_id = cstr(name_off)
            elif cmd == LC_MAIN:
                sl.has_main = True
            elif cmd == LC_UNIXTHREAD:
                sl.has_unixthread = True
            elif cmd == LC_SYMTAB:
                symoff, nsyms, stroff, strsize = struct.unpack(e + "IIII", body[8:24])
                symtab = (symoff, nsyms, stroff, strsize, e)
            p += cmdsize
        if symtab:
            symoff, nsyms, stroff, strsize, e = symtab
            entsz = 16 if is64 else 12
            strs = data[base + stroff:base + stroff + strsize]
            for i in range(nsyms):
                o = base + symoff + i * entsz
                n_strx, n_type, _n_sect, n_desc = struct.unpack(
                    e + "IBBH", data[o:o + 8])
                if n_type & 0x0E == 0x00 and n_strx and n_strx < len(strs):
                    end = strs.find(b"\x00", n_strx)
                    name = strs[n_strx:end if end >= 0 else len(strs)].decode(
                        "utf-8", "surrogateescape")
                    sl.symtab_undef[name] = bool(n_desc & N_WEAK_REF)
        return sl

    def slice_for(self, arch):
        if arch in self.slices:
            return self.slices[arch]
        return next(iter(self.slices.values()), None) if self.slices else None


def find_tool(name):
    for cand in (["xcrun", "--find", name],):
        try:
            out = subprocess.run(cand, capture_output=True, text=True, timeout=30)
            if out.returncode == 0 and out.stdout.strip():
                return out.stdout.strip()
        except Exception:
            pass
    import shutil
    w = shutil.which(name)
    if w:
        return w
    p = "/Library/Developer/CommandLineTools/usr/bin/" + name
    return p if os.path.exists(p) else None


class Checker:
    def __init__(self, root, arch, ref_root, kind, repo_root):
        self.root = os.path.realpath(root)
        self.arch = arch
        self.ref_root = os.path.realpath(ref_root) if ref_root else None
        self.kind = kind
        self.repo_root = repo_root
        self.tag = arch
        self.fails = 0
        self.warns = 0
        self.images = {}       # host realpath -> Image
        self.host_of_guest = {}  # guest path -> host path or None
        self.trie = {}         # host realpath -> set
        self.binds = {}        # host realpath -> (dict sym->(kind,lib), dict weak)
        self.nm_undef = {}     # host realpath -> set

    # -- reporting ------------------------------------------------------
    def line(self, status, label, detail=""):
        if status == "FAIL":
            self.fails += 1
        elif status == "WARN":
            self.warns += 1
        print("%-46s %s %s" % (label, status, detail))

    def ok(self, label, detail=""):
        self.line("PASS", label, detail)

    def fail(self, label, detail=""):
        self.line("FAIL", label, detail)

    def warn(self, label, detail=""):
        self.line("WARN", label, detail)

    def info(self, label, detail=""):
        self.line("INFO", label, detail)

    # -- paths ----------------------------------------------------------
    def host_path(self, guest):
        """Guest absolute path -> host path inside root, or None (missing/
        dangling/escaping)."""
        if guest in self.host_of_guest:
            return self.host_of_guest[guest]
        hp = os.path.join(self.root, guest.lstrip("/"))
        res = None
        if os.path.lexists(hp):
            rp = os.path.realpath(hp)
            if rp == self.root or rp.startswith(self.root + os.sep):
                res = hp
        self.host_of_guest[guest] = res
        return res

    def ref_host_path(self, guest):
        if not self.ref_root:
            return None
        hp = os.path.join(self.ref_root, guest.lstrip("/"))
        if os.path.lexists(hp):
            rp = os.path.realpath(hp)
            if rp == self.ref_root or rp.startswith(self.ref_root + os.sep):
                return hp
        return None

    def exists(self, guest):
        return self.host_path(guest) is not None

    def ref_exists(self, guest):
        return self.ref_host_path(guest) is not None

    def image(self, host):
        rp = os.path.realpath(host)
        if rp not in self.images:
            try:
                self.images[rp] = Image(rp)
            except Exception as ex:  # unreadable etc.
                im = Image.__new__(Image)
                im.path, im.is_script, im.script_interp = rp, False, None
                im.archs, im.slices, im.error = [], {}, str(ex)
                self.images[rp] = im
        return self.images[rp]

    # -- load resolution --------------------------------------------------
    def expand(self, s, loader_guest, main_guest):
        ld = os.path.dirname(loader_guest)
        ex = os.path.dirname(main_guest) if main_guest else ld
        return s.replace("@loader_path", ld).replace("@executable_path", ex)

    def resolve_load(self, loader_guest, loadname, rpaths, main_guest):
        """Return (guest_path_or_None, used_fallback)."""
        cands = []
        if loadname.startswith("@rpath/"):
            rest = loadname[len("@rpath/"):]
            for rp in rpaths:
                base = self.expand(rp, loader_guest, main_guest)
                cands.append(os.path.normpath(os.path.join(base, rest)))
        elif loadname.startswith("@loader_path/") or loadname.startswith("@executable_path/"):
            cands.append(os.path.normpath(
                self.expand(loadname, loader_guest, main_guest)))
        elif loadname.startswith("/"):
            cands.append(os.path.normpath(loadname))
        fallback = False
        if not any(self.exists(c) for c in cands):
            # dyld also searches the standard system paths for bare names.
            if "/" not in loadname:
                cands += ["/usr/lib/" + loadname,
                          "/usr/lib/system/" + loadname]
                fallback = True
        for c in cands:
            if self.exists(c):
                return c, fallback
        return None, fallback

    def loads_of(self, guest, main_guest):
        """[(kind,name,compat,current,resolved_guest)] for a Mach-O guest."""
        hp = self.host_path(guest)
        if hp is None:
            return []
        im = self.image(hp)
        sl = im.slice_for(self.arch)
        if sl is None:
            return []
        out = []
        for kind, name, compat, cur in sl.loads:
            rg, _fb = self.resolve_load(guest, name, sl.rpaths, main_guest)
            out.append((kind, name, compat, cur, rg))
        return out

    def closure(self, starts, main_guest):
        seen = {}   # guest -> host
        queue = list(starts)
        while queue:
            g = queue.pop(0)
            if g in seen:
                continue
            hp = self.host_path(g)
            if hp is None:
                continue
            seen[g] = hp
            for _k, _n, _c, _cur, rg in self.loads_of(g, main_guest):
                if rg and rg not in seen:
                    queue.append(rg)
        return seen

    # -- llvm tools -------------------------------------------------------
    def tool_exports(self, host):
        rp = os.path.realpath(host)
        if rp in self.trie:
            return self.trie[rp]
        syms = set()
        out = subprocess.run([self.objdump, "--macho", "--exports-trie", host],
                             capture_output=True, text=True, timeout=120)
        for line in out.stdout.splitlines():
            line = line.strip()
            m = re.match(r"\[re-export\]\s+(\S+)", line)
            if m:
                syms.add(m.group(1))
                continue
            m = re.match(r"0x[0-9a-fA-F]+\s+(\S+)", line)
            if m:
                syms.add(m.group(1))
        self.trie[rp] = syms
        return syms

    def tool_binds(self, host):
        # Returns (eager, lazy, weak): sym -> liblabel.  Eager = --bind
        # (pointer binds dyld must satisfy at load), lazy = --lazy-bind
        # (resolved on first call), weak = --weak-bind plus rows annotated
        # "(weak_import)" in the eager table (out.sym token comes last).
        rp = os.path.realpath(host)
        if rp in self.binds:
            return self.binds[rp]
        eager, lazy, weak = {}, {}, {}

        def parse(args, dest):
            out = subprocess.run([self.objdump, "--macho"] + args + [host],
                                 capture_output=True, text=True, timeout=120)
            for line in out.stdout.splitlines():
                t = line.split()
                if len(t) >= 5 and t[0].startswith("__"):
                    if t[-1] == "(weak_import)" and len(t) >= 6:
                        weak[t[-2]] = t[-3]
                    else:
                        dest[t[-1]] = t[-2]

        parse(["--bind"], eager)
        parse(["--lazy-bind"], lazy)
        parse(["--weak-bind"], weak)
        self.binds[rp] = (eager, lazy, weak)
        return self.binds[rp]

    def tool_undef(self, host):
        rp = os.path.realpath(host)
        if rp in self.nm_undef:
            return self.nm_undef[rp]
        syms = set()
        if self.nm:
            out = subprocess.run([self.nm, "-u", host],
                                 capture_output=True, text=True, timeout=120)
            for line in out.stdout.splitlines():
                t = line.split()
                if t and t[0] != "Undefined":
                    syms.add(t[-1])
        self.nm_undef[rp] = syms
        return syms

    def expanded_exports(self, guest, main_guest, seen=None):
        """Exports of guest plus its LC_REEXPORT_DYLIB chain (trie view)."""
        if seen is None:
            seen = set()
        if guest in seen:
            return set()
        seen.add(guest)
        hp = self.host_path(guest)
        if hp is None:
            return set()
        out = set(self.tool_exports(hp))
        im = self.image(hp)
        sl = im.slice_for(self.arch)
        if sl:
            for kind, name, _c, _cur in sl.loads:
                if kind != "reexport":
                    continue
                rg, _fb = self.resolve_load(guest, name, sl.rpaths, main_guest)
                if rg:
                    out |= self.expanded_exports(rg, main_guest, seen)
        return out

    @staticmethod
    def lib_labels(guest, image):
        """Candidate short library labels for a loaded file."""
        names = {os.path.basename(guest)}
        sl = image.slice_for("arm64") or image.slice_for("x86_64")
        if sl and sl.id_dylib:
            names.add(os.path.basename(sl.id_dylib[0]))
        labels = set()
        for n in names:
            labels.add(n)
            stem = n[:-len(".dylib")] if n.endswith(".dylib") else n
            labels.add(stem)
            labels.add(re.sub(r"\.[A-Za-z0-9]+$", "", stem))
        return labels

    def analyze_file(self, guest, dyld_guest):
        """Symbol analysis for one closure file (no printing)."""
        hp = self.host_path(guest)
        im = self.image(hp)
        loaded = self.closure([guest], guest)
        union = set(self.tool_exports(hp))
        dhp = self.host_path(dyld_guest)
        if dhp:
            union |= self.tool_exports(dhp)
        for g in loaded:
            union |= self.tool_exports(self.host_path(g))
        eager, lazy, weak = self.tool_binds(hp)
        ghosts = self.tool_undef(hp) - set(eager) - set(lazy) - set(weak)
        sl = im.slice_for(self.arch)
        if sl:
            ghosts -= {n for n, w in sl.symtab_undef.items() if w}
        label_map = {}
        for g in loaded:
            for lab in self.lib_labels(g, self.image(self.host_path(g))):
                label_map.setdefault(lab, g)
        wrong_lib = 0
        for table in (eager, lazy):
            for sym, liblab in table.items():
                if liblab in (None, "flat-namespace") or liblab not in label_map:
                    continue
                tgt = label_map[liblab]
                if tgt == guest:
                    continue
                if sym not in self.expanded_exports(tgt, guest) and sym in union:
                    wrong_lib += 1
        return {
            "loaded": loaded, "union": union,
            "eager": eager, "lazy": lazy, "weak": weak,
            "eager_unres": sorted(set(eager) - union),
            "lazy_unres": sorted(set(lazy) - union),
            "weak_unres": sorted(set(weak) - union),
            "ghosts": ghosts, "wrong_lib": wrong_lib,
        }

    def ref_checker(self):
        if getattr(self, "_refck", None) is None:
            ref_arch = "x86_64" if self.arch == "arm64" else "arm64"
            ck = Checker(self.ref_root, ref_arch, None, "sysroot",
                         self.repo_root)
            ck.objdump, ck.nm = self.objdump, self.nm
            ck._lazy_cache = {}
            self._refck = ck
        return self._refck

    def ref_lazy_unresolved(self, guest, dyld_guest):
        """Lazy unresolved symbols of the same guest file in ref root."""
        ck = self.ref_checker()
        if guest not in ck._lazy_cache:
            if ck.host_path(guest) is None:
                ck._lazy_cache[guest] = None
            else:
                ck._lazy_cache[guest] = set(
                    ck.analyze_file(guest, dyld_guest)["lazy_unres"])
        return ck._lazy_cache[guest]

    # -- main scan ----------------------------------------------------------
    def run(self):
        self.objdump = find_tool("llvm-objdump")
        self.nm = find_tool("llvm-nm")
        if not self.objdump:
            print("SKIP: llvm-objdump not found (xcrun --find llvm-objdump)")
            return 2
        if self.kind == "auto":
            self.kind = "image" if self.exists(
                "/private/etc/master.passwd") else "sysroot"
        self.info("%s-kind" % self.tag, self.kind)

        # Kernel dyld path (source of truth for LC_LOAD_DYLINKER).
        kernel_dyld = "/usr/lib/dyld"
        mld = os.path.join(self.repo_root,
                           "Kernel/xnu/bsd/kern/mach_loader.c")
        if os.path.exists(mld):
            m = re.search(r'#define\s+DEFAULT_DYLD_PATH\s+"([^"]+)"',
                          open(mld, encoding="utf-8", errors="replace").read())
            if m:
                kernel_dyld = m.group(1)
                self.ok("%s-kernel-dyld-path" % self.tag,
                        "%s (mach_loader.c DEFAULT_DYLD_PATH)" % kernel_dyld)

        # ---- assemble boot set -----------------------------------------
        boot = []        # (guest, core_bool, origin)
        seen_boot = set()

        def add_boot(guest, core, origin):
            if guest not in seen_boot:
                seen_boot.add(guest)
                boot.append((guest, core, origin))

        for g in CORE_BOOT:
            add_boot("/" + g, True, "core")
        for g in EXTRA_BOOT:
            add_boot("/" + g, False, "core-extra")

        plist_programs = []
        for d in PLIST_DIRS:
            hp = self.host_path("/" + d)
            if hp is None or not os.path.isdir(hp):
                continue
            for fn in sorted(os.listdir(hp)):
                if not fn.endswith(".plist"):
                    continue
                gp = "/" + d + "/" + fn
                try:
                    with open(os.path.join(hp, fn), "rb") as f:
                        pl = plistlib.load(f)
                except Exception as ex:
                    self.fail("%s-plist-parse-%s" % (self.tag, fn), str(ex))
                    continue
                prog = None
                args = pl.get("ProgramArguments") or []
                if args:
                    prog = args[0]
                elif pl.get("Program"):
                    prog = pl["Program"]
                if prog:
                    plist_programs.append((gp, prog))
                    add_boot(prog, True, "plist:" + fn)
                # reference-root byte comparison
                if self.ref_root:
                    rp = self.ref_host_path(gp)
                    if rp is None:
                        self.fail("%s-plist-ref-%s" % (self.tag, fn),
                                  "present here, absent in ref root")
                    else:
                        same = open(os.path.join(hp, fn), "rb").read() == \
                            open(rp, "rb").read()
                        if same:
                            self.ok("%s-plist-same-%s" % (self.tag, fn),
                                    "byte-identical to ref root")
                        else:
                            self.warn("%s-plist-same-%s" % (self.tag, fn),
                                      "differs from ref root")

        rc_files = []
        for base in ("/private/etc", "/etc"):
            hp = self.host_path(base)
            if hp is None or not os.path.isdir(hp):
                continue
            for fn in sorted(os.listdir(hp)):
                if fn == "rc" or fn.startswith("rc."):
                    gp = ("/private/etc/" if base == "/private/etc"
                          else "/etc/") + fn
                    rc_files.append(gp)
                    add_boot(gp, True, "rc")
            # rc.d subdir (FreeBSD-style), if present
            rcd = os.path.join(hp, "rc.d")
            if os.path.isdir(rcd):
                for fn in sorted(os.listdir(rcd)):
                    gp = base + "/rc.d/" + fn
                    rc_files.append(gp)
                    add_boot(gp, True, "rc.d")
        if rc_files:
            self.info("%s-rc-files" % self.tag,
                      "%d: %s" % (len(rc_files), ", ".join(rc_files)))
        else:
            self.info("%s-rc-files" % self.tag,
                      "none (launchd is PID 1; same model in ref root)"
                      if self.ref_root else "none")

        # ---- presence ----------------------------------------------------
        boot_guests = []
        for guest, core, origin in boot:
            hp = self.host_path(guest)
            if hp is None:
                if core:
                    self.fail("%s-boot-missing-%s" % (self.tag, guest),
                              "core boot file absent (%s)" % origin)
                elif self.ref_exists(guest):
                    self.fail("%s-boot-missing-%s" % (self.tag, guest),
                              "present in ref root, absent here (%s)" % origin)
                elif self.ref_root:
                    self.warn("%s-boot-absent-%s" % (self.tag, guest),
                              "absent in both roots (%s)" % origin)
                else:
                    self.warn("%s-boot-absent-%s" % (self.tag, guest),
                              "absent (%s)" % origin)
                continue
            boot_guests.append(guest)

        # Scripts in boot set: interpreter must exist.
        dyld_guest = kernel_dyld
        for guest in list(boot_guests):
            hp = self.host_path(guest)
            im = self.image(hp)
            if im.is_script:
                interp = im.script_interp
                if interp and self.exists(interp):
                    self.ok("%s-script-interp-%s" % (self.tag, guest),
                            "#! %s present" % interp)
                    if interp not in boot_guests:
                        boot_guests.append(interp)
                elif interp:
                    self.fail("%s-script-interp-%s" % (self.tag, guest),
                              "#! %s absent" % interp)

        macho_boot = []
        for guest in boot_guests:
            im = self.image(self.host_path(guest))
            if not im.is_script:
                macho_boot.append(guest)
                if im.error:
                    self.fail("%s-boot-macho-%s" % (self.tag, guest), im.error)

        # ---- closure ------------------------------------------------------
        # Union closure over all boot Mach-Os (main = each file itself for
        # @executable_path in library loads; dyld uses loader-relative).
        closure_guests = set()
        missing_edges = []
        id_mismatch = {}
        for guest in macho_boot:
            cl = self.closure([guest], guest)
            closure_guests |= set(cl)
            for g in cl:
                for kind, name, compat, cur, rg in self.loads_of(g, guest):
                    if rg is None and kind != "weak":
                        missing_edges.append((g, kind, name))
                    if rg:
                        rim = self.image(self.host_path(rg))
                        rsl = rim.slice_for(self.arch)
                        if rsl and rsl.id_dylib and rsl.id_dylib[0] != rg:
                            id_mismatch.setdefault(rg, set()).add(
                                rsl.id_dylib[0])

        for g, kind, name in sorted(missing_edges):
            self.fail("%s-dep-missing-%s" % (self.tag, g),
                      "%s load %s not in root" % (kind, name))
        if not missing_edges:
            self.ok("%s-deps-exist" % self.tag,
                    "all %d closure dylibs present (weak loads: see WARN)"
                    % len(closure_guests))

        # ---- arch ---------------------------------------------------------
        bad_arch = 0
        for guest in sorted(closure_guests):
            im = self.image(self.host_path(guest))
            if self.arch not in im.archs:
                bad_arch += 1
                self.fail("%s-arch-%s" % (self.tag, guest),
                          "archs %s, want %s" % (" ".join(im.archs),
                                                 self.arch))
        if not bad_arch:
            self.ok("%s-arch-all" % self.tag,
                    "%d files carry %s" % (len(closure_guests), self.arch))

        for guest, ids in sorted(id_mismatch.items()):
            self.warn("%s-id-mismatch-%s" % (self.tag, guest),
                      "install name %s (loaded via %s)"
                      % (", ".join(sorted(ids)), guest))

        # ---- dyld -----------------------------------------------------------
        dyld_hp = self.host_path(dyld_guest)
        dyld_exports = set()
        if dyld_hp is None:
            self.fail("%s-dyld-missing" % self.tag,
                      "%s absent (kernel DEFAULT_DYLD_PATH)" % dyld_guest)
        else:
            dyld_exports = self.tool_exports(dyld_hp)
            dim = self.image(dyld_hp)
            dsl = dim.slice_for(self.arch)
            if dsl is None:
                self.fail("%s-dyld-arch" % self.tag, "no %s slice" % self.arch)
            else:
                checks = [
                    ("id-dylinker", dsl.dylinker_id == dyld_guest,
                     "LC_ID_DYLINKER=%r" % dsl.dylinker_id),
                    ("unixthread-entry", dsl.has_unixthread,
                     "LC_UNIXTHREAD entry" if dsl.has_unixthread else "no entry command"),
                    ("filetype", dsl.filetype == MH_DYLINKER,
                     "filetype=%d (MH_DYLINKER=7)" % dsl.filetype),
                    ("no-loads", not dsl.loads,
                     "%d LC_LOAD_DYLIB" % len(dsl.loads)),
                ]
                for nm_, good, det in checks:
                    (self.ok if good else self.fail)(
                        "%s-dyld-%s" % (self.tag, nm_), det)

        # ---- executables: dylinker + entry --------------------------------
        for guest in macho_boot:
            im = self.image(self.host_path(guest))
            sl = im.slice_for(self.arch)
            if sl is None or sl.filetype != MH_EXECUTE:
                continue
            lbl = "%s-exec-%s" % (self.tag, guest)
            if sl.dylinker_load != kernel_dyld:
                self.fail(lbl, "LC_LOAD_DYLINKER=%r want %r (kernel)"
                          % (sl.dylinker_load, kernel_dyld))
            elif not (sl.has_main or sl.has_unixthread):
                self.fail(lbl, "no LC_MAIN/LC_UNIXTHREAD entry")
            else:
                entry = "LC_MAIN" if sl.has_main else "LC_UNIXTHREAD"
                self.ok(lbl, "dylinker %s, %s" % (kernel_dyld, entry))

        # ---- symbols ---------------------------------------------------------
        # Eager binds must resolve at load: any unresolved eager bind is a
        # FAIL on either arch.  Lazy binds resolve on first call: unresolved
        # lazy binds are a FAIL unless the identical (file, symbol) is also
        # lazily unresolved in the ref root (pre-existing both-arch gap,
        # e.g. IOKit's IOHID/CF-private SPI -- Docs/arm64/A3b.md A3c note).
        # Parity lazy unresolved are reported as WARN and counted in the
        # summary, never hidden.
        total_unresolved = 0
        total_parity_lazy = 0
        for guest in sorted(closure_guests):
            hp = self.host_path(guest)
            im = self.image(hp)
            if im.is_script or im.error:
                continue
            an = self.analyze_file(guest, dyld_guest)
            lbl = "%s-symbols-%s" % (self.tag, guest)
            best = "%d eager + %d lazy binds via %d loaded dylibs" % (
                len(an["eager"]), len(an["lazy"]), len(an["loaded"]))
            if an["eager_unres"]:
                total_unresolved += len(an["eager_unres"])
                self.fail(lbl, "%d unresolved eager binds: %s (%s)"
                          % (len(an["eager_unres"]),
                             ", ".join(an["eager_unres"][:8]), best))
            parity, new_lazy = [], []
            if an["lazy_unres"]:
                refl = self.ref_lazy_unresolved(guest, dyld_guest) \
                    if self.ref_root else None
                for s in an["lazy_unres"]:
                    (parity if refl and s in refl else new_lazy).append(s)
            if new_lazy:
                total_unresolved += len(new_lazy)
                self.fail(lbl, "%d unresolved lazy binds: %s (%s)"
                          % (len(new_lazy), ", ".join(new_lazy[:8]), best))
            if parity:
                total_parity_lazy += len(parity)
                self.warn(lbl + "-parity-lazy",
                          "%d lazy binds unresolved identically in ref "
                          "root (pre-existing): %s"
                          % (len(parity), ", ".join(parity[:8])))
            if not an["eager_unres"] and not new_lazy:
                self.ok(lbl, best + ("; %d parity-lazy pre-existing"
                                     % len(parity) if parity else ""))
            if an["weak_unres"]:
                self.warn(lbl + "-weak",
                          "%d weak binds unresolved (allowed): %s"
                          % (len(an["weak_unres"]),
                             ", ".join(an["weak_unres"][:8])))
            # symtab-only undefineds (no bind op): dyld never resolves them.
            if an["ghosts"]:
                self.info(lbl + "-symtab-ghosts",
                          "%d undefined symtab entries with no bind op "
                          "(pre-existing dead refs)" % len(an["ghosts"]))
            if an["wrong_lib"]:
                self.warn(lbl + "-wronglib",
                          "%d binds exported outside their named library"
                          % an["wrong_lib"])

        # ---- /etc consistency ----------------------------------------------
        self.check_etc(kernel_dyld)

        print("wA3d-bootpath-%s: %s (%d FAIL, %d WARN, closure=%d files, "
              "unresolved binds=%d, parity-lazy=%d)"
              % (self.arch,
                 "PASS" if self.fails == 0 else "FAIL",
                 self.fails, self.warns, len(closure_guests),
                 total_unresolved, total_parity_lazy))
        return 0 if self.fails == 0 else 1

    def check_etc(self, kernel_dyld):
        t = self.tag
        # mkimage-staged files
        for fn in MKIMAGE_ETC:
            g = "/private/etc/" + fn
            if self.exists(g):
                self.ok("%s-etc-%s" % (t, fn), "present")
            elif self.kind == "sysroot":
                src = os.path.join(self.repo_root, "BSD/etc", fn)
                if os.path.exists(src):
                    self.ok("%s-etc-%s" % (t, fn),
                            "absent in sysroot; mkimage-staged from BSD/etc")
                else:
                    self.fail("%s-etc-%s" % (t, fn),
                              "absent in sysroot and no BSD/etc source")
            else:
                self.fail("%s-etc-%s" % (t, fn),
                          "absent in image root (mkimage must stage it)")

        # Present-in-ref-but-absent-here is a FAIL for boot-relevant etc.
        # Consistent absence/presence is judged per file below.
        def etc_item(name, guest, absent_why):
            here, there = self.exists(guest), self.ref_exists(guest)
            lbl = "%s-etc-%s" % (t, name)
            if here and there:
                self.ok(lbl, "present in both roots")
            elif here and self.ref_root:
                self.warn(lbl, "present here, absent in ref root")
            elif here:
                self.ok(lbl, "present")
            elif there:
                self.fail(lbl, "present in ref root, ABSENT here")
            else:
                self.ok(lbl, "absent in both: " + absent_why)

        etc_item("ttys", "/private/etc/ttys",
                 "no ttys reader on boot path (getty via launchd plist "
                 "'-' console; init/ttys model unused)")
        etc_item("pwd.db", "/private/etc/pwd.db",
                 "no pwd.db reader (libsystem_info file module reads "
                 "master.passwd directly)")
        etc_item("pam.d-login", "/private/etc/pam.d/login",
                 "ravyn login is PAM-free by design (login.c header)")
        if self.exists("/private/etc/pam.d") and not \
                self.exists("/private/etc/pam.d/login"):
            self.warn("%s-etc-pam.d-login" % t, "pam.d present, login absent")
        # pam.d/login present both: byte compare
        if self.exists("/private/etc/pam.d/login") and \
                self.ref_exists("/private/etc/pam.d/login"):
            same = open(self.host_path("/private/etc/pam.d/login"), "rb").read() == \
                open(self.ref_host_path("/private/etc/pam.d/login"), "rb").read()
            if not same:
                self.warn("%s-etc-pam.d-login-same" % t, "differs from ref")

        # gettytab / paths parity with ref root
        for fn in ("gettytab", "paths"):
            g = "/private/etc/" + fn
            if self.exists(g) and self.ref_exists(g):
                same = open(self.host_path(g), "rb").read() == \
                    open(self.ref_host_path(g), "rb").read()
                (self.ok if same else self.warn)(
                    "%s-etc-%s-same" % (t, fn),
                    "byte-identical to ref root" if same else "differs from ref")
            elif not self.exists(g):
                self.fail("%s-etc-%s" % (t, fn), "absent")

        # master.passwd root shell must exist (image mode / staged source)
        mp = "/private/etc/master.passwd"
        mp_host = self.host_path(mp)
        mp_src = None
        if mp_host:
            mp_src = mp_host
        elif self.kind == "sysroot":
            cand = os.path.join(self.repo_root, "BSD/etc/master.passwd")
            if os.path.exists(cand):
                mp_src = cand
        if mp_src:
            root_shell = None
            for line in open(mp_src, encoding="utf-8", errors="replace"):
                if line.startswith("#") or not line.strip():
                    continue
                parts = line.rstrip("\n").split(":")
                if parts[0] == "root" and len(parts) == 10:
                    root_shell = parts[9]
            if root_shell:
                if self.exists(root_shell):
                    self.ok("%s-etc-root-shell" % t,
                            "root shell %s present" % root_shell)
                else:
                    self.fail("%s-etc-root-shell" % t,
                              "root shell %s absent" % root_shell)

        # shells list
        shells_host = self.host_path("/private/etc/shells")
        if not shells_host and self.kind == "sysroot":
            cand = os.path.join(self.repo_root, "BSD/etc/shells")
            shells_host = cand if os.path.exists(cand) else None
        if shells_host:
            for line in open(shells_host, encoding="utf-8", errors="replace"):
                s = line.strip()
                if not s or s.startswith("#"):
                    continue
                if self.exists(s):
                    self.ok("%s-shell-%s" % (t, s.lstrip("/")), "present")
                elif self.ref_exists(s):
                    self.fail("%s-shell-%s" % (t, s.lstrip("/")),
                              "present in ref root, absent here")
                else:
                    self.warn("%s-shell-%s" % (t, s.lstrip("/")),
                              "listed but absent in both roots")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", required=True, help="sysroot or mounted image")
    ap.add_argument("--arch", required=True, choices=["arm64", "x86_64"])
    ap.add_argument("--ref-root", default=None,
                    help="reference root (other arch sysroot) for parity")
    ap.add_argument("--kind", default="auto",
                    choices=["auto", "sysroot", "image"])
    ap.add_argument("--repo-root", default=None)
    a = ap.parse_args(argv)
    if not os.path.isdir(a.root):
        print("SKIP: root not a directory: %s" % a.root)
        return 2
    repo = a.repo_root or os.path.realpath(
        os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    ck = Checker(a.root, a.arch, a.ref_root, a.kind, repo)
    return ck.run()


if __name__ == "__main__":
    sys.exit(main())
