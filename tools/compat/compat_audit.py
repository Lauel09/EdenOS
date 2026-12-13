#!/usr/bin/env python3
"""compat_audit -- macOS binary-compatibility audit for eden/ravynOS.

Compares the host Mac's system libraries (read through the dyld shared
cache with ``dyld_info``) against the arm64 staging sysroot and writes a
ranked gap report.  Pure Python + Apple's dyld_info, so it runs on any
host (arm64 or x86_64); the architecture it compares is the host's.

Dimensions per library:
  * install name, current/compatibility version (LC_ID_DYLIB)
  * re-exported libraries (transitive closure used for symbol resolution)
  * exported symbols (dyld_info -exports), direct and closed
  * ObjC classes and instance/class methods (host: live runtime dump via
    tools/compat/host_objc_dump.m because dyld_info refuses cache images;
    sysroot: dyld_info -objc on the real file)
  * Mach-O features of the staged file: arm64e subtype,
    LC_DYLD_CHAINED_FIXUPS, LC_CODE_SIGNATURE, macOS minos/platform

Import weighting scans host binaries (/usr/bin, /usr/sbin,
/System/Applications) and counts how many of them import each symbol.

Usage (from the repository root):
  python3 tools/compat/compat_audit.py \
      --sysroot ../build/sysroot-arm64 --out out/A15/compat \
      --report Docs/compat/GAPS.md

Facts only: every number comes from the host dyld/cache or the staged
file; nothing is guessed.  Host cache images are dyld-optimized (their
chained fixups and code signature live in the cache, not the load
commands), which the report states where it matters.
"""

import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DYLD_INFO = shutil.which("dyld_info") or "/usr/bin/dyld_info"

# --- tracked targets -------------------------------------------------------

FRAMEWORKS = [
    # (display name, private framework?)
    ("CoreFoundation", False),
    ("Foundation", False),
    ("AppKit", False),
    ("CoreGraphics", False),
    ("CoreText", False),
    ("CoreServices", False),
    ("CoreData", False),
    ("ApplicationServices", False),
    ("Cocoa", False),
    ("QuartzCore", False),
    ("OpenGL", False),
    ("IOKit", False),
    ("Security", False),
    ("SkyLight", True),
]

# System sub-libraries: the staged ones plus the Apple sub-libraries real
# programs reference most.  A host-only name in this list is itself a gap.
SYSTEM_LIBS = [
    "libsystem_kernel.dylib", "libsystem_c.dylib", "libsystem_malloc.dylib",
    "libsystem_platform.dylib", "libsystem_pthread.dylib", "libsystem_m.dylib",
    "libsystem_info.dylib", "libsystem_dnssd.dylib", "libsystem_notify.dylib",
    "libsystem_trace.dylib", "libsystem_asl.dylib", "libsystem_blocks.dylib",
    "libsystem_coreservices.dylib", "libsystem_darwin.dylib",
    "libsystem_featureflags.dylib", "libsystem_sandbox.dylib",
    "libsystem_secinit.dylib", "libsystem_network.dylib",
    "libsystem_symptoms.dylib", "libsystem_collections.dylib",
    "libsystem_configuration.dylib", "libsystem_containermanager.dylib",
    "libsystem_eligibility.dylib", "libsystem_extension.dylib",
    "libsystem_kmod.dylib", "libsystem_mach.dylib",
    "libsystem_networkextension.dylib", "libsystem_oslog.dylib",
    "libsystem_sysctl.dylib", "libsystem_telemetry.dylib",
    "libsystem_trust.dylib", "libsystem_util.dylib", "libsystem_voucher.dylib",
    "libcache.dylib", "libcommonCrypto.dylib", "libcompiler_rt.dylib",
    "libcopyfile.dylib", "libCrashReporterClient.dylib", "libdispatch.dylib",
    "libdyld.dylib", "liblaunch.dylib", "libmacho.dylib",
    "libquarantine.dylib", "libremovefile.dylib", "libunwind.dylib",
    "libxpc.dylib",
]

TOP_LIBS = [
    # (display name, host path, sysroot-relative path)
    ("libSystem.B.dylib", "/usr/lib/libSystem.B.dylib",
     "usr/lib/libSystem.B.dylib"),
    ("libobjc.A.dylib", "/usr/lib/libobjc.A.dylib",
     "usr/lib/libobjc.A.dylib"),
    ("libc++.1.dylib", "/usr/lib/libc++.1.dylib", "usr/lib/libc++.1.dylib"),
    ("libcache.dylib", "/usr/lib/system/libcache.dylib",
     "usr/lib/system/libcache.dylib"),
]

IMPORT_ROOTS = ["/usr/bin", "/usr/sbin"]
APP_ROOTS = ["/System/Applications", "/System/Applications/Utilities"]


def run(cmd, timeout=180):
    try:
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           timeout=timeout)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if p.returncode != 0:
        return None
    return p.stdout.decode("utf-8", "replace")


def sw_vers():
    out = run(["sw_vers"]) or ""
    d = {}
    for line in out.splitlines():
        k, _, v = line.partition(":")
        d[k.strip()] = v.strip()
    return d


def sdk_version():
    out = run(["xcrun", "--show-sdk-version"]) or ""
    return out.strip()


def macho_slice_info(path):
    """cputype/subtype/filetype from the first 32 bytes (arch-neutral)."""
    try:
        with open(path, "rb") as f:
            hdr = f.read(32)
    except OSError:
        return None
    if len(hdr) < 32:
        return None
    magic = int.from_bytes(hdr[0:4], "little")
    if magic not in (0xFEEDFACF, 0xFEEDFACE, 0xCAFEBABE, 0xBEBAFECA):
        # FAT binaries: not produced by our build, report only.
        if int.from_bytes(hdr[0:4], "big") in (0xCAFEBABE, 0xBEBAFECA):
            return {"arch": "fat"}
        return None
    is64 = magic == 0xFEEDFACF
    if not is64:
        return {"arch": "32-bit"}
    cputype = int.from_bytes(hdr[4:8], "little")
    cpusub = int.from_bytes(hdr[8:12], "little")
    if cputype == 0x0100000C:
        sub = cpusub & 0x00FFFFFF
        return {"arch": "arm64e" if sub == 2 else "arm64",
                "cputype": cputype, "cpusubtype": cpusub}
    if cputype == 0x01000007:
        sub = cpusub & 0x00FFFFFF
        return {"arch": "x86_64h" if sub == 8 else "x86_64",
                "cputype": cputype, "cpusubtype": cpusub}
    return {"arch": "cputype=%#x" % cputype}


# --- dyld_info parsers -----------------------------------------------------

_EXPORT_RE = re.compile(
    r"^\s+0x([0-9A-Fa-f]+)\s+(\S+?)(?:\s+\[[^\]]*\])?\s*$")
_REEXPORT_RE = re.compile(
    r"^\s+\[re-export\]\s+(\S+?)(?:\s+\((?:(\S+)\s+from\s+)?(?:from\s+)?(\S+)\))?\s*$")
_IMPORT_RE = re.compile(r"^\s+0x([0-9A-Fa-f]+)\s+(\S+)\s+\(from (.+)\)\s*$")
_SECTION_RE = re.compile(r"^    -([a-z_]+):")


def dyld_info(path, flags, arch=None):
    cmd = [DYLD_INFO]
    if arch:
        cmd += ["-arch", arch]
    cmd += flags + [path]
    return run(cmd)


def parse_exports(text):
    if not text:
        return set()
    out = set()
    in_sec = False
    for line in text.splitlines():
        if line.lstrip().startswith("-exports:"):
            in_sec = True
            continue
        if not in_sec:
            continue
        m = _EXPORT_RE.match(line)
        if m:
            out.add(m.group(2))
            continue
        m = _REEXPORT_RE.match(line)
        if m:
            # "[re-export] _strlen (__platform_strlen from libsystem_platform)"
            out.add(m.group(1))
            if m.group(2):
                out.add(m.group(2))
            continue
        if line and not line.startswith(("    ", "\t")):
            in_sec = False
    return out


def parse_imports(text):
    """-> ([(symbol, from_lib)], set(from_lib)) from combined output."""
    if not text:
        return [], set()
    imports = []
    libs = set()
    in_imp = in_libs = False
    for line in text.splitlines():
        if line.lstrip().startswith("-imports:"):
            in_imp, in_libs = True, False
            continue
        if line.lstrip().startswith("-linked_dylibs:"):
            in_libs, in_imp = True, False
            continue
        if line.startswith(("    -", "Load command")) or (
                line and not line.startswith(("    ", "\t"))):
            in_imp = in_libs = False
        if in_imp:
            m = _IMPORT_RE.match(line)
            if m:
                imports.append((m.group(2), m.group(3)))
        elif in_libs:
            s = line.strip()
            if not s or s.startswith("-") or s.startswith("attributes"):
                continue
            # Entries are "weak-link /path" or a plain path.
            p = s.split()[-1]
            if p.startswith("/"):
                libs.add(p)
    return imports, libs


def parse_load_commands(text):
    if not text:
        return []
    blocks = []
    cur = None
    for line in text.splitlines():
        if line.startswith("Load command #"):
            if cur is not None:
                blocks.append(cur)
            cur = {}
            continue
        if cur is None:
            continue
        m = re.match(r"^\s+([A-Za-z_0-9.\[\]-]+):\s*(.*)$", line)
        if m and m.group(1) not in cur:
            cur[m.group(1)] = m.group(2).strip()
    if cur is not None:
        blocks.append(cur)
    return blocks


def lc_summary(blocks):
    d = {"id": None, "build": None, "reexports": [], "flags": []}
    flagset = set()
    for b in blocks:
        cmd = b.get("cmd", "")
        if cmd == "LC_ID_DYLIB":
            d["id"] = {"name": b.get("name", "").strip('"'),
                       "cur": b.get("cur-vers", ""),
                       "compat": b.get("compat-vers", "")}
        elif cmd == "LC_REEXPORT_DYLIB":
            n = b.get("name", "").strip('"')
            if n:
                d["reexports"].append(n)
        elif cmd == "LC_BUILD_VERSION" and b.get("platform") == "macOS":
            if d["build"] is None:
                d["build"] = {"platform": "macOS",
                              "minos": b.get("min-OS", ""),
                              "sdk": b.get("sdk", "")}
        elif cmd in ("LC_DYLD_CHAINED_FIXUPS", "LC_DYLD_INFO_ONLY",
                     "LC_DYLD_EXPORTS_TRIE", "LC_CODE_SIGNATURE",
                     "LC_DYLD_INFO"):
            flagset.add(cmd)
    d["flags"] = sorted(flagset)
    return d


def dylib_alias(path_or_name):
    base = os.path.basename(path_or_name.strip('"'))
    if base.endswith(".framework"):
        return base[:-len(".framework")]
    m = re.match(r"^(.*?)(\.[A-Za-z0-9]+)?\.dylib$", base)
    if m:
        return m.group(1)
    return base


# --- objc metadata ---------------------------------------------------------

OBJC_DUMP_SRC = r'''
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        void *h = dlopen(argv[i], RTLD_NOW | RTLD_LOCAL);
        if (!h) { printf("DLERR\t%s\t%s\n", argv[i], dlerror()); }
    }
    unsigned int count = 0;
    Class *classes = objc_copyClassList(&count);
    for (unsigned int i = 0; i < count; i++) {
        Class cls = classes[i];
        const char *img = class_getImageName(cls);
        if (!img) continue;
        int idx = -1;
        for (int j = 1; j < argc; j++) {
            if (strcmp(img, argv[j]) == 0) { idx = j; break; }
        }
        if (idx < 0) continue;
        const char *path = argv[idx];
        Class sup = class_getSuperclass(cls);
        printf("CLASS\t%s\t%s\t%s\n", path, class_getName(cls),
               sup ? class_getName(sup) : "");
        unsigned int mc = 0;
        Method *ml = class_copyMethodList(cls, &mc);
        for (unsigned int k = 0; k < mc; k++)
            printf("M\t%s\t%s\t-\t%s\n", path, class_getName(cls),
                   sel_getName(method_getName(ml[k])));
        free(ml);
        Class meta = object_getClass(cls);
        if (meta) {
            Method *cml = class_copyMethodList(meta, &mc);
            for (unsigned int k = 0; k < mc; k++)
                printf("M\t%s\t%s\t+\t%s\n", path, class_getName(cls),
                       sel_getName(method_getName(cml[k])));
            free(cml);
        }
    }
    free(classes);
    return 0;
}
'''


def build_objc_dumper(outdir):
    exe = os.path.join(outdir, "host_objc_dump")
    src = os.path.join(outdir, "host_objc_dump.m")
    if os.path.exists(exe):
        return exe
    os.makedirs(outdir, exist_ok=True)
    with open(src, "w") as f:
        f.write(OBJC_DUMP_SRC)
    arch = "arm64" if platform.machine() == "arm64" else "x86_64"
    p = subprocess.run(["xcrun", "clang", "-arch", arch, "-O1", "-o", exe,
                        src, "-framework", "Foundation"],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != 0:
        return None
    return exe


def dump_host_objc(exe, paths, outdir):
    """-> {path: {"classes": {name: {"super": s, "methods": set()}}}}"""
    result = {p: {"classes": {}} for p in paths}
    if not exe or not paths:
        return result, "host-objc-dump-unavailable"
    try:
        p = subprocess.run([exe] + paths, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=300)
    except (OSError, subprocess.TimeoutExpired):
        return result, "host-objc-dump-timeout"
    if p.returncode != 0:
        return result, "host-objc-dump-rc=%d" % p.returncode
    for line in p.stdout.decode("utf-8", "replace").splitlines():
        parts = line.split("\t")
        if parts[0] == "CLASS" and len(parts) >= 4:
            result.setdefault(parts[1], {"classes": {}})
            result[parts[1]]["classes"].setdefault(
                parts[2], {"super": parts[3], "methods": set()})
        elif parts[0] == "M" and len(parts) >= 5:
            c = result.setdefault(parts[1], {"classes": {}})["classes"]
            c.setdefault(parts[2], {"super": "", "methods": set()})
            c[parts[2]]["methods"].add(parts[3] + parts[4])
    return result, None


_IFACE_RE = re.compile(r"^\s+@interface\s+([^\s:(]+)(?:\s*\([^)]*\))?"
                       r"(?:\s*:\s*([^\s<]+))?")
_METHOD_RE = re.compile(r"^\s+0x[0-9A-Fa-f]+\s+([-+])\[([^\s\]]+)\s+([^\]]+)\]")


def parse_sysroot_objc(text):
    classes = {}
    for line in (text or "").splitlines():
        m = _IFACE_RE.match(line)
        if m:
            name = m.group(1)
            if name and not name.startswith("_"):
                classes.setdefault(name, {"super": m.group(2) or "",
                                          "methods": set()})
            elif name:
                classes.setdefault(name, {"super": m.group(2) or "",
                                          "methods": set()})
            continue
        m = _METHOD_RE.match(line)
        if m and m.group(2) in classes:
            classes[m.group(2)]["methods"].add(m.group(1) + m.group(3))
    return classes


# --- target discovery ------------------------------------------------------

def framework_paths(root, name, private):
    sub = "PrivateFrameworks" if private else "Frameworks"
    base = os.path.join(root, "System/Library", sub, name + ".framework")
    vers = os.path.join(base, "Versions")
    cur = os.path.join(vers, "Current")
    try:
        link = os.readlink(cur)
    except OSError:
        link = None
    if link:
        return os.path.join(vers, link, name), base
    if os.path.isdir(vers):
        for entry in sorted(os.listdir(vers)):
            if entry in ("Current",):
                continue
            p = os.path.join(vers, entry, name)
            return p, base
    return os.path.join(base, name), base


class Target:
    def __init__(self, name, kind, host_path, ours_rel, aliases):
        self.name = name
        self.kind = kind
        self.host_path = host_path
        self.ours_rel = ours_rel
        self.aliases = aliases
        self.host = {}
        self.ours = {}
        self.host_objc = None
        self.ours_objc = None
        self.missing = set()
        self.missing_direct = set()
        self.weighted = 0
        self.objc_missing = []
        self.objc_methods_missing = 0
        self.usage = 0
        self.score = 0.0

    @property
    def ours_path(self):
        return os.path.join(self.sysroot, self.ours_rel)


def build_targets(sysroot):
    targets = []
    for name, private in FRAMEWORKS:
        hp, _ = framework_paths("/", name, private)
        op, _ = framework_paths(sysroot, name, private)
        rel = os.path.relpath(op, sysroot)
        targets.append(Target(name, "framework", hp, rel, [name]))
    sysdir = os.path.join(sysroot, "usr/lib/system")
    staged = set()
    if os.path.isdir(sysdir):
        staged = {f for f in os.listdir(sysdir) if f.endswith(".dylib")}
    for name in sorted(set(SYSTEM_LIBS) | staged):
        targets.append(Target(name, "system", "/usr/lib/system/" + name,
                              "usr/lib/system/" + name,
                              [dylib_alias(name)]))
    for name, hp, rel in TOP_LIBS:
        targets.append(Target(name, "dylib", hp, rel, [dylib_alias(name)]))
    return targets


# --- cache -----------------------------------------------------------------

class Cache:
    def __init__(self, path):
        self.path = path
        os.makedirs(path, exist_ok=True)
        self.key = None

    def get(self, key, fn):
        h = hashlib.sha256(key.encode()).hexdigest()[:32]
        fp = os.path.join(self.path, h + ".json")
        if os.path.exists(fp):
            try:
                with open(fp) as f:
                    return json.load(f)
            except (OSError, ValueError):
                pass
        val = fn()
        try:
            with open(fp, "w") as f:
                json.dump(val, f)
        except OSError:
            pass
        return val


# --- main analysis ---------------------------------------------------------

def analyse_target(t, cache, host_tag, objc_exe, objc_paths, outdir):
    def cached(key, fn):
        return cache.get(key, fn)

    ours_exists = os.path.exists(t.ours_path)
    # host exports / load commands
    host_arch = ("arm64e" if platform.machine() == "arm64" else "x86_64")
    def host_exports():
        for arch in (host_arch, "arm64", None):
            txt = dyld_info(t.host_path, ["-exports"], arch)
            if txt:
                return sorted(parse_exports(txt))
        return None
    def host_lc():
        for arch in (host_arch, "arm64", None):
            txt = dyld_info(t.host_path, ["-load_commands"], arch)
            if txt:
                return [lc_summary(parse_load_commands(txt))]
        return None
    he = cached("host-exports|%s|%s" % (host_tag, t.host_path), host_exports)
    hlc = cached("host-lc|%s|%s" % (host_tag, t.host_path), host_lc)
    t.host = {"exports": set(he) if he is not None else None,
              "lc": hlc[0] if hlc else None}
    # sysroot exports / load commands
    if ours_exists:
        st = os.stat(t.ours_path)
        tag = "%s|%d|%d" % (t.ours_path, st.st_mtime_ns, st.st_size)
        def ours_exports():
            txt = dyld_info(t.ours_path, ["-exports"])
            return sorted(parse_exports(txt)) if txt else []
        def ours_lc():
            txt = dyld_info(t.ours_path, ["-load_commands"])
            return [lc_summary(parse_load_commands(txt))] if txt else None
        oe = cached("ours-exports|" + tag, ours_exports)
        olc = cached("ours-lc|" + tag, ours_lc)
        t.ours = {"exports": set(oe), "lc": olc[0] if olc else None,
                  "arch": macho_slice_info(t.ours_path)}
    else:
        t.ours = {"exports": None, "lc": None, "arch": None}

    # objc: the host side is pre-dumped once for all frameworks in main().
    if ours_exists:
        st = os.stat(t.ours_path)
        def ours_objc():
            txt = dyld_info(t.ours_path, ["-objc"])
            raw = parse_sysroot_objc(txt) if txt else {}
            return {c: {"super": v["super"], "methods": sorted(v["methods"])}
                    for c, v in raw.items()}
        t.ours_objc = cached("ours-objc|%s|%d|%d" % (t.ours_path, st.st_mtime_ns,
                                                     st.st_size), ours_objc)
    else:
        t.ours_objc = {}
    return t


def symbol_closure(targets, side):
    """Resolve reexport closure per target for a side ('host'/'ours')."""
    by_install = {}
    by_alias = {}
    for t in targets:
        info = t.host if side == "host" else t.ours
        lc = info.get("lc")
        if lc and lc.get("id"):
            by_install[lc["id"]["name"]] = t
        by_alias[t.name] = t
        for a in t.aliases:
            by_alias.setdefault(a, t)
    closed = {}
    direct = {}
    for t in targets:
        info = t.host if side == "host" else t.ours
        ex = info.get("exports")
        direct[t.name] = set(ex) if ex else set()
        seen = set()
        stack = [t]
        union = set()
        while stack:
            cur = stack.pop()
            if cur.name in seen:
                continue
            seen.add(cur.name)
            ci = cur.host if side == "host" else cur.ours
            ce = ci.get("exports")
            if ce:
                union |= set(ce)
            clc = ci.get("lc")
            if clc:
                for r in clc.get("reexports", []):
                    rt = by_install.get(r)
                    if rt is None:
                        rt = by_alias.get(dylib_alias(r))
                    if rt is not None and rt.name not in seen:
                        stack.append(rt)
        closed[t.name] = union
    return direct, closed


def scan_imports(cache, host_tag, jobs):
    """Count, for each host binary, which symbols and libraries it imports."""
    binaries = []
    for root in IMPORT_ROOTS + APP_ROOTS:
        if not os.path.isdir(root):
            continue
        if root.startswith("/System/Applications"):
            for app in sorted(os.listdir(root)):
                macos = os.path.join(root, app, "Contents", "MacOS")
                if not os.path.isdir(macos):
                    continue
                for f in sorted(os.listdir(macos)):
                    p = os.path.join(macos, f)
                    if os.path.isfile(p):
                        binaries.append(p)
        else:
            for f in sorted(os.listdir(root)):
                p = os.path.join(root, f)
                if os.path.isfile(p):
                    binaries.append(p)
    arch = "arm64e" if platform.machine() == "arm64" else "x86_64"

    def one(path):
        try:
            st = os.stat(path)
        except OSError:
            return None
        tag = "%s|%d|%d|%s" % (path, st.st_mtime_ns, st.st_size, host_tag)

        def work():
            for a in (arch, "arm64", None):
                txt = dyld_info(path, ["-imports", "-linked_dylibs"], a)
                if txt:
                    imps, libs = parse_imports(txt)
                    if imps or libs:
                        return {"imports": imps, "libs": sorted(libs)}
            return {"imports": [], "libs": []}
        return path, cache.get("imports|" + tag, work)

    results = {}
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        for r in ex.map(one, binaries):
            if r and r[1] and (r[1]["imports"] or r[1]["libs"]):
                results[r[0]] = r[1]
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sysroot", default=os.path.join(REPO, "..",
                                                      "build", "sysroot-arm64"))
    ap.add_argument("--out", default=os.path.join(REPO, "out", "A15", "compat"))
    ap.add_argument("--report", default=os.path.join(REPO, "Docs", "compat",
                                                     "GAPS.md"))
    ap.add_argument("--quick", action="store_true",
                    help="skip the host app import-weighting scan")
    ap.add_argument("--jobs", type=int, default=8)
    args = ap.parse_args()

    sysroot = os.path.abspath(args.sysroot)
    outdir = os.path.abspath(args.out)
    os.makedirs(outdir, exist_ok=True)
    cache = Cache(os.path.join(outdir, "cache"))
    host_tag = json.dumps(sw_vers(), sort_keys=True) + "|sdk" + sdk_version()
    started = time.time()

    targets = build_targets(sysroot)
    for t in targets:
        t.sysroot = sysroot

    objc_exe = build_objc_dumper(outdir)
    host_objc_frameworks = [t.host_path for t in targets
                            if t.kind == "framework"]
    # Pre-dump host objc for all frameworks in one host process.
    print("compat_audit: host objc dump (%d frameworks)" % len(host_objc_frameworks),
          file=sys.stderr)
    all_objc, objc_err = dump_host_objc(objc_exe, host_objc_frameworks, outdir)
    with open(os.path.join(outdir, "host-objc.json"), "w") as f:
        json.dump({k: {c: {"super": v["super"],
                           "methods": sorted(v["methods"])}
                      for c, v in all_objc[k]["classes"].items()}
                   for k in all_objc}, f)

    print("compat_audit: %d targets, dyld_info=%s" % (len(targets), DYLD_INFO),
          file=sys.stderr)
    for t in targets:
        analyse_target(t, cache, host_tag, objc_exe, host_objc_frameworks,
                       outdir)
    # Replace host objc with the pre-dumped structures (avoid per-target dump).
    for t in targets:
        if t.kind == "framework":
            t.host_objc = all_objc.get(t.host_path, {"classes": {}})["classes"]

    # Import weighting.
    imports = {}
    if args.quick:
        print("compat_audit: --quick, no import weighting", file=sys.stderr)
    else:
        print("compat_audit: scanning host binaries for imports", file=sys.stderr)
        imports = scan_imports(cache, host_tag, args.jobs)
    sym_weight = {}
    lib_usage = {}
    from_usage = {}
    for path, info in imports.items():
        seen_libs = set()
        seen_from = set()
        for sym, from_lib in info.get("imports", []):
            sym_weight[sym] = sym_weight.get(sym, 0) + 1
            seen_from.add(from_lib)
        for lib in seen_from:
            from_usage[lib] = from_usage.get(lib, 0) + 1
        for lib in info.get("libs", []):
            seen_libs.add(dylib_alias(lib))
        for lib in seen_libs:
            lib_usage[lib] = lib_usage.get(lib, 0) + 1

    # Symbol sets and gaps.
    hdirect, hclosed = symbol_closure(targets, "host")
    odirect, oclosed = symbol_closure(targets, "ours")
    for t in targets:
        hc = hclosed.get(t.name, set())
        oc = oclosed.get(t.name, set())
        t.missing = hc - oc
        t.missing_direct = hdirect.get(t.name, set()) - odirect.get(t.name, set())
        t.weighted = sum(sym_weight.get(s, 0) for s in t.missing)
        # ObjC gaps.
        ho = t.host_objc or {}
        oo = t.ours_objc or {}
        t.objc_missing = sorted(set(ho) - set(oo))
        mm = 0
        for c in set(ho) & set(oo):
            mm += len(set(ho[c]["methods"]) - set(oo[c]["methods"]))
        t.objc_methods_missing = mm
        # Usage: binaries that link the library or import a symbol from it.
        t.usage = max([lib_usage.get(a, 0) for a in t.aliases] +
                      [from_usage.get(a, 0) for a in t.aliases] + [0])
        # Feature penalties.
        pen = 0.0
        hlc = t.host.get("lc")
        olc = t.ours.get("lc")
        if hlc and olc and hlc.get("id") and olc.get("id"):
            if hlc["id"]["name"] != olc["id"]["name"]:
                pen += 100
            if hlc["id"].get("compat") != olc["id"].get("compat"):
                pen += 50
        if t.ours.get("exports") is None:
            pen += 200  # library absent entirely
        elif "LC_DYLD_CHAINED_FIXUPS" not in (olc or {}).get("flags", set()):
            pen += 30
        t.score = t.weighted + 0.1 * len(t.missing_direct) + \
            4.0 * len(t.objc_missing) + pen

    write_report(args.report, targets, sym_weight, lib_usage, imports,
                 host_tag, sysroot, started, objc_err, hclosed, oclosed)
    with open(os.path.join(outdir, "gaps.json"), "w") as f:
        json.dump({
            "host": sw_vers(), "sdk": sdk_version(), "sysroot": sysroot,
            "generated": time.strftime("%Y-%m-%dT%H:%M:%S"),
            "binaries_scanned": len(imports),
            "targets": [{
                "name": t.name, "kind": t.kind,
                "host_path": t.host_path,
                "ours_path": t.ours_rel,
                "ours_present": t.ours.get("exports") is not None,
                "host_exports": len(t.host.get("exports") or []),
                "ours_exports": len(t.ours.get("exports") or []),
                "missing": len(t.missing),
                "missing_direct": len(t.missing_direct),
                "missing_weighted": t.weighted,
                "objc_host": len(t.host_objc or {}),
                "objc_ours": len(t.ours_objc or {}),
                "objc_missing": len(t.objc_missing),
                "objc_methods_missing": t.objc_methods_missing,
                "usage": t.usage,
                "score": round(t.score, 1),
                "install_name_host": (t.host.get("lc") or {}).get("id"),
                "install_name_ours": (t.ours.get("lc") or {}).get("id"),
                "minos_host": ((t.host.get("lc") or {}).get("build") or {}).get("minos"),
                "minos_ours": ((t.ours.get("lc") or {}).get("build") or {}).get("minos"),
                "flags_host": sorted((t.host.get("lc") or {}).get("flags", [])),
                "flags_ours": sorted((t.ours.get("lc") or {}).get("flags", [])),
                "arch_ours": t.ours.get("arch"),
                "top_missing": [
                    [s, sym_weight.get(s, 0)] for s in
                    sorted(t.missing, key=lambda s: (-sym_weight.get(s, 0), s))[:50]],
                "objc_missing_list": t.objc_missing[:200],
            } for t in targets],
        }, f, indent=1)
    print("compat_audit: wrote %s and %s (%.1fs)" %
          (args.report, os.path.join(outdir, "gaps.json"),
           time.time() - started), file=sys.stderr)


def fmt_ver(d):
    if not d:
        return "?"
    return "%s (compat %s)" % (d.get("cur", "?"), d.get("compat", "?"))


def write_report(path, targets, sym_weight, lib_usage, imports, host_tag,
                 sysroot, started, objc_err, hclosed, oclosed):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    ranked = sorted(targets, key=lambda t: (-t.score, t.name))
    lines = []
    w = lines.append
    w("# macOS binary-compatibility gap report")
    w("")
    w("Generated by `tools/compat/compat_audit.py` at %s." %
      time.strftime("%Y-%m-%d %H:%M:%S"))
    w("")
    host = sw_vers()
    w("- Host: macOS %s (%s), architecture %s, SDK %s" %
      (host.get("ProductVersion", "?"), host.get("BuildVersion", "?"),
       platform.machine(), sdk_version()))
    w("- Staged sysroot: `%s`" % sysroot)
    w("- Host system libraries read through the dyld shared cache with "
      "`dyld_info`; host ObjC metadata dumped from the live runtime "
      "(dyld_info refuses `-objc` for cache images).")
    w("- Host binaries scanned for import weighting: %d "
      "(`/usr/bin`, `/usr/sbin`, `/System/Applications`)." % len(imports))
    w("- Score = weighted missing imports + 0.1 x direct missing exports + "
      "4 x missing ObjC classes + feature penalties "
      "(absent library 200, install-name 100, compat-version 50, "
      "no chained fixups 30). Higher = larger compatibility gap.")
    w("- Objective-C classes are those whose defining image is the framework "
      "itself (host `class_getImageName`, sysroot `dyld_info -objc`).")
    w("")
    w("## Ranked summary")
    w("")
    w("| # | library | kind | host exp | ours exp | missing (direct) | "
      "weighted | ObjC host/ours/miss | apps | score |")
    w("|---|---|---|---|---|---|---|---|---|---|")
    for i, t in enumerate(ranked, 1):
        ho = len(t.host_objc or {})
        oo = len(t.ours_objc or {})
        w("| %d | %s | %s | %s | %s | %d (%d) | %d | %d/%d/%d | %d | %.0f |" % (
            i, t.name, t.kind,
            len(t.host.get("exports") or []) if t.host.get("exports") is not None else "n/a",
            len(t.ours.get("exports") or []) if t.ours.get("exports") is not None else "ABSENT",
            len(t.missing), len(t.missing_direct), t.weighted, ho, oo,
            len(t.objc_missing), t.usage, t.score))
    w("")
    w("`missing (direct)` counts only symbols the library itself exports; "
      "`missing` follows Apple's re-export graph (an import attributed to "
      "AppKit may be satisfied by a library AppKit re-exports), so a "
      "missing count that drops to zero after adding a re-export is a "
      "re-export-list gap, not a missing implementation. `weighted` sums, "
      "over every missing exported symbol, the number of scanned host "
      "binaries that import that symbol; it is the best single measure of "
      "how much installed software would fail. `apps` is the number of "
      "scanned host binaries that link the library or import a symbol "
      "attributed to it.")
    w("")
    w("## Host-binary launch blockers")
    w("")
    w("These gaps fail a host binary in dyld before any code runs, so they "
      "outrank the symbol counts below:")
    w("")
    blockers = 0
    for t in targets:
        if t.ours.get("exports") is None:
            if t.host.get("exports") is None:
                continue  # host library not present/readable: not a gap
            w("- **%s is absent** from the sysroot (%d host exports, "
              "%d ObjC classes, %d scanned apps link it)." %
              (t.name, len(t.host.get("exports") or []),
               len(t.host_objc or {}), t.usage))
            blockers += 1
        elif (t.host_objc or {}):
            host_classes = set(t.host_objc or {})
            have = set(t.ours_objc or {})
            # A class symbol can also be satisfied by a re-export (ravyn's
            # CoreFoundation re-exports the toll-free bridged classes from
            # Foundation); parse_exports includes re-exports.
            reexp = {c for c in host_classes - have
                     if ("_OBJC_CLASS_$_" + c) in (t.ours.get("exports") or set())}
            avail = have | reexp
            if not avail:
                w("- **%s exports 0 of %d host ObjC classes.** Host binaries "
                  "bind `_OBJC_CLASS_$_*` two-level to the defining library; "
                  "a missing class is `dyld: Symbol not found` at launch." %
                  (t.name, len(host_classes)))
                blockers += 1
            elif len(avail) < len(host_classes):
                missing = sorted(host_classes - avail)
                shown = ", ".join(missing[:12])
                if len(missing) > 12:
                    shown += ", ... (%d more)" % (len(missing) - 12)
                w("- **%s exports %d of %d host ObjC classes** "
                  "(%d re-exported); missing: %s." %
                  (t.name, len(avail), len(host_classes), len(reexp), shown))
        elif t.kind == "framework" and (t.host.get("lc") or {}).get("reexports") \
                and not (t.ours.get("lc") or {}).get("reexports"):
            w("- **%s lost Apple's re-export list** (%d re-exported "
              "libraries on the host, none here): imports Apple resolves "
              "through it fail at bind time." %
              (t.name, len((t.host.get("lc") or {}).get("reexports", []))))
            blockers += 1
    if not blockers:
        w("- none detected by these checks.")
    w("")
    w("CoreFoundation is the critical one for Foundation-based apps: "
      "Apple defines the toll-free bridged classes (`NSArray`, "
      "`NSDictionary`, `NSData`, `NSDate`, ...) in CoreFoundation, and "
      "host Foundation binaries bind those class symbols to "
      "CoreFoundation even when they only `#import <Foundation/...>`. "
      "The staged arm64 CoreFoundation re-exports the bridged classes that "
      "ravyn's Foundation defines (`Frameworks/CoreFoundation/"
      "A8ObjCClassReexports`); classes it lists as missing are CF-private "
      "ones with no Foundation implementation yet.")
    w("")
    w("## Top missing symbols across all libraries")
    w("")
    w("Only imports whose named library is missing the symbol are listed "
      "(weight = host binaries importing it from that library), so a symbol "
      "that another library's re-export already satisfies does not appear.")
    w("")
    w("| symbol | imported from | library missing it | host binaries |")
    w("|---|---|---|---|")
    from_weight = {}
    for _p, info in imports.items():
        for sym, from_lib in info.get("imports", []):
            from_weight[(sym, from_lib)] = from_weight.get((sym, from_lib), 0) + 1
    alias_to_target = {}
    for t in targets:
        for a in t.aliases:
            alias_to_target.setdefault(a, t)
    allmiss = []
    for (sym, from_lib), wt in from_weight.items():
        t = alias_to_target.get(from_lib)
        if t is None:
            continue
        if sym in hclosed.get(t.name, set()) and \
                sym not in oclosed.get(t.name, set()):
            allmiss.append((wt, t.name, sym, from_lib))
    allmiss.sort(key=lambda x: (-x[0], x[2]))
    for wt, lib, s, frm in allmiss[:60]:
        w("| `%s` | %s | %s | %d |" % (s, frm, lib, wt))
    if not allmiss:
        w("| (none) | | | |")
    w("")
    w("## Library detail")
    w("")
    for t in ranked:
        if t.score <= 0 and t.name not in ("Foundation", "AppKit"):
            continue
        w("### %s" % t.name)
        w("")
        hlc = t.host.get("lc") or {}
        olc = t.ours.get("lc") or {}
        w("- staged file: `%s`%s" % (t.ours_rel,
                                     "" if t.ours.get("exports") is not None
                                     else " — **ABSENT**"))
        w("- install name: host `%s` / ours `%s`" %
          ((hlc.get("id") or {}).get("name", "?"),
           (olc.get("id") or {}).get("name", "?")))
        w("- version: host %s / ours %s" % (fmt_ver(hlc.get("id")),
                                            fmt_ver(olc.get("id"))))
        hb = hlc.get("build") or {}
        ob = olc.get("build") or {}
        w("- macOS minos: host %s / ours %s" % (hb.get("minos", "?"),
                                                ob.get("minos", "?")))
        oarch = (t.ours.get("arch") or {}).get("arch", "?")
        oflags = sorted(olc.get("flags", []))
        w("- ours features: arch %s; %s" % (
            oarch,
            ", ".join(oflags) if oflags else "no dyld feature load commands"))
        if olc.get("reexports"):
            w("- ours reexports: %s" % ", ".join(olc["reexports"]))
        w("- exports: host %s, ours %s, missing %d (direct %d), weighted %d" %
          (len(t.host.get("exports") or []) if t.host.get("exports") is not None else "n/a",
           len(t.ours.get("exports") or []) if t.ours.get("exports") is not None else 0,
           len(t.missing), len(t.missing_direct), t.weighted))
        w("- ObjC: host %d classes, ours %d, missing %d; methods missing %d" %
          (len(t.host_objc or {}), len(t.ours_objc or {}),
           len(t.objc_missing), t.objc_methods_missing))
        def tw(sym):
            return sum(from_weight.get((sym, a), 0) for a in t.aliases)
        miss = sorted(t.missing, key=lambda s: (-tw(s), s))
        if miss:
            w("")
            w("| missing symbol | imported from this library |")
            w("|---|---|")
            for s in miss[:30]:
                w("| `%s` | %d |" % (s, tw(s)))
            if len(miss) > 30:
                w("| … %d more | |" % (len(miss) - 30))
        if t.objc_missing:
            w("")
            w("Missing ObjC classes (first 40 of %d): %s" %
              (len(t.objc_missing),
               ", ".join("`%s`" % c for c in t.objc_missing[:40])))
        w("")
    w("## Feature reference")
    w("")
    w("Host executables (e.g. `/usr/bin/true`) are built with "
      "LC_DYLD_CHAINED_FIXUPS, an ad-hoc LC_CODE_SIGNATURE and macOS minos "
      "26.3.  Host shared-cache images do not carry those two load commands "
      "in the file (dyld keeps fixups/signature at cache level), so the "
      "host column for libraries reports install name and minos only.")
    w("")
    w("Staged libraries that lack LC_DYLD_CHAINED_FIXUPS link the legacy way "
      "(`LC_DYLD_INFO_ONLY`); dyld in the guest already runs chained-fixup "
      "executables (PROTO2), so this is not a blocker for running host "
      "binaries but it is a divergence from what current macOS produces.")
    w("")
    if objc_err:
        w("> Note: host ObjC dump status: %s" % objc_err)
        w("")
    w("## Ownership / next actions")
    w("")
    w("- `Libraries/dyld`: chained fixups for staged libraries, arm64e "
      "instruction support if host binaries select arm64e (A15).")
    w("- `libobjc` / libSystem umbrella exports: A15.")
    w("- Foundation/CoreGraphics build coverage: A12; CF/launchd/XPC: A11; "
      "WindowServer/SkyLight: A14.")
    w("- Missing symbols in a framework owned by another lane are listed "
      "here for that lane; this file is the shared gap list.")
    w("")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    sys.exit(main())
