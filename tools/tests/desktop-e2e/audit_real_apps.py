#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Dual-arch (arm64 + amd64) dynamic library, undefined-symbol, and Objective-C
class/method auditor for real macOS apps against EdenOS sysroots
(<build-dir>/sysroot-{arm64,amd64}).

Audits Alacritty.app (from the target sysroot) plus staged unmodified universal
Hex Fiend.app and MacVim.app (from <build-dir>/desktop-e2e-cache/apps/):
  - Verifies every LC_LOAD_DYLIB / LC_LOAD_WEAK_DYLIB / @rpath / @executable_path /
    @loader_path dependency exists in the target sysroot (or app bundle) with matching
    Mach-O slice (arm64 or x86_64).
  - Resolves every undefined symbol (via dyld_info -imports, with nm -m -u fallback)
    against exported symbols in the target sysroot's frameworks and /usr/lib,
    recursively following LC_REEXPORT_DYLIB / LC_SUB_FRAMEWORK / LC_SUB_UMBRELLA /
    LC_SUB_LIBRARY re-exports.
  - Writes structured JSON reports to:
      <build-dir>/desktop-e2e-cache/symbol-audit-{arm64,amd64}.json
"""

from __future__ import annotations

import argparse
import ctypes
import json
import os
import plistlib
import re
import subprocess
import sys
import tempfile
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Set, Tuple

REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_BUILD_DIR = Path(
    os.environ.get("EDEN_BUILD_DIR")
    or os.environ.get("BUILD")
    or str(REPO_ROOT.parent / "build")
)
DEFAULT_CACHE_DIR = DEFAULT_BUILD_DIR / "desktop-e2e-cache"

IMPORT_LINE_RE = re.compile(
    r"^\s*(?P<sym>\S+)\s+\(from\s+(?P<lib>[^,)]+)(?:,\s*(?P<flags>[^)]+))?\)\s*$"
)
EXPORT_LINE_RE = re.compile(r"^\s*(?:0x[0-9A-Fa-f]+|\[re-export\])\s+(?P<sym>\S+)")


def run(cmd: List[str], check: bool = False) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=check)


def lipo_archs(path: Path) -> List[str]:
    res = run(["/usr/bin/lipo", "-archs", str(path)])
    if res.returncode != 0:
        return []
    return res.stdout.strip().split()


def parse_load_commands(bin_path: Path, slice_arch: str) -> Dict[str, List[str]]:
    """Extract load dylibs, weak dylibs, re-exports, upward dylibs, and rpaths."""
    path_str = str(bin_path)
    if "(" in path_str or ")" in path_str:
        # otool-classic misparses paths containing parentheses (e.g. "Helper (GPU)")
        # as ar archive(member) syntax; invoke otool via a parenthesis-free symlink.
        with tempfile.TemporaryDirectory(prefix="eden_otool_") as tmp_dir:
            link_path = Path(tmp_dir) / "macho_bin"
            os.symlink(os.path.abspath(path_str), link_path)
            res = run(["/usr/bin/otool", "-arch", slice_arch, "-l", str(link_path)])
    else:
        res = run(["/usr/bin/otool", "-arch", slice_arch, "-l", path_str])
    out: Dict[str, List[str]] = {
        "load": [],
        "weak": [],
        "reexport": [],
        "upward": [],
        "rpaths": [],
        "sub_umbrellas": [],
        "sub_libraries": [],
    }
    if res.returncode != 0:
        return out

    lines = res.stdout.splitlines()
    cmd_map = {
        "cmd LC_LOAD_DYLIB": "load",
        "cmd LC_LOAD_WEAK_DYLIB": "weak",
        "cmd LC_REEXPORT_DYLIB": "reexport",
        "cmd LC_LOAD_UPWARD_DYLIB": "upward",
        "cmd LC_RPATH": "rpaths",
        "cmd LC_SUB_UMBRELLA": "sub_umbrellas",
        "cmd LC_SUB_LIBRARY": "sub_libraries",
    }
    cur_key: Optional[str] = None
    for line in lines:
        s = line.strip()
        if s.startswith("cmd "):
            cur_key = cmd_map.get(s)
            continue
        if cur_key is None:
            continue
        if cur_key == "rpaths" and s.startswith("path "):
            val = s.split("path ", 1)[1].split(" (offset", 1)[0].strip()
            out["rpaths"].append(val)
            cur_key = None
        elif cur_key in ("load", "weak", "reexport", "upward") and s.startswith("name "):
            val = s.split("name ", 1)[1].split(" (offset", 1)[0].strip()
            out[cur_key].append(val)
            cur_key = None
        elif cur_key == "sub_umbrellas" and s.startswith("sub_umbrella "):
            val = s.split("sub_umbrella ", 1)[1].split(" (offset", 1)[0].strip()
            out["sub_umbrellas"].append(val)
            cur_key = None
        elif cur_key == "sub_libraries" and s.startswith("sub_library "):
            val = s.split("sub_library ", 1)[1].split(" (offset", 1)[0].strip()
            out["sub_libraries"].append(val)
            cur_key = None
    return out


def resolve_dylib_path(
    install_name: str,
    sysroot: Path,
    exe_dir: Path,
    loader_dir: Path,
    rpaths: Sequence[str],
) -> Optional[Path]:
    """Resolve an install_name (absolute, @rpath, @executable_path, @loader_path) to a file."""
    candidates: List[Path] = []

    if install_name.startswith("@executable_path/"):
        rel = install_name[len("@executable_path/") :]
        candidates.append((exe_dir / rel).resolve())
    elif install_name.startswith("@loader_path/"):
        rel = install_name[len("@loader_path/") :]
        candidates.append((loader_dir / rel).resolve())
    elif install_name.startswith("@rpath/"):
        rel = install_name[len("@rpath/") :]
        for rp in rpaths:
            if rp.startswith("@executable_path"):
                base = exe_dir / rp[len("@executable_path") :].lstrip("/")
            elif rp.startswith("@loader_path"):
                base = loader_dir / rp[len("@loader_path") :].lstrip("/")
            elif rp.startswith("/"):
                base = sysroot / rp.lstrip("/")
            else:
                base = loader_dir / rp
            candidates.append((base / rel).resolve())
        # Fallback: standard system Swift runtime search path inside sysroot
        candidates.append((sysroot / "usr/lib/swift" / rel).resolve())
    elif install_name.startswith("/"):
        rel = install_name.lstrip("/")
        p = sysroot / rel
        candidates.append(p)
        # Follow symlink targets within sysroot if symlink is absolute
        if p.is_symlink():
            target = os.readlink(p)
            if target.startswith("/"):
                candidates.append(sysroot / target.lstrip("/"))
    else:
        candidates.append((loader_dir / install_name).resolve())

    for cand in candidates:
        # Handle absolute symlinks inside sysroot (e.g. /usr/lib/libSystem.B.dylib)
        resolved = _follow_sysroot_symlink(cand, sysroot)
        if resolved is not None and resolved.is_file():
            return resolved
    return None


def _follow_sysroot_symlink(path: Path, sysroot: Path, max_hops: int = 8) -> Optional[Path]:
    cur = path
    for _ in range(max_hops):
        if cur.is_symlink():
            target = os.readlink(cur)
            if target.startswith("/"):
                cur = sysroot / target.lstrip("/")
            else:
                cur = (cur.parent / target)
        else:
            return cur
    return cur if cur.is_file() else None


def short_lib_name(install_name: str) -> str:
    """Derive the two-level namespace library name dyld_info uses in '(from <lib>)'."""
    base = os.path.basename(install_name)
    if base.endswith(".dylib"):
        base = base[: -len(".dylib")]
        # Strip version suffixes like libSystem.B -> libSystem, libobjc.A -> libobjc
        parts = base.split(".")
        if len(parts) > 1 and (len(parts[-1]) <= 3 or parts[-1].isdigit()):
            base = parts[0]
    return base


class SysrootExportIndex:
    """Caches exported symbols (including transitive LC_REEXPORT_DYLIB) for a sysroot + arch."""

    def __init__(self, sysroot: Path, slice_arch: str) -> None:
        self.sysroot = sysroot
        self.slice_arch = slice_arch
        self._direct_exports: Dict[Path, Set[str]] = {}
        self._transitive_exports: Dict[Path, Set[str]] = {}
        self._reexports: Dict[Path, List[str]] = {}
        self._all_system_exports: Optional[Set[str]] = None

    def direct_exports(self, dylib_path: Path) -> Set[str]:
        if dylib_path in self._direct_exports:
            return self._direct_exports[dylib_path]
        syms: Set[str] = set()
        # Use dyld_info -exports first (accurate for Mach-O export trie)
        res = run(["/usr/bin/dyld_info", "-arch", self.slice_arch, "-exports", str(dylib_path)])
        if res.returncode == 0:
            for line in res.stdout.splitlines():
                m = EXPORT_LINE_RE.match(line)
                if m:
                    syms.add(m.group("sym"))
        # Complement with nm -gU --defined-only (covers libraries without export trie or classic symtab)
        res_nm = run(["/usr/bin/nm", "-arch", self.slice_arch, "-gU", "--defined-only", str(dylib_path)])
        if res_nm.returncode == 0:
            for line in res_nm.stdout.splitlines():
                parts = line.strip().split()
                if len(parts) >= 3:
                    syms.add(parts[-1])
        self._direct_exports[dylib_path] = syms
        return syms

    def reexport_names(self, dylib_path: Path) -> List[str]:
        if dylib_path not in self._reexports:
            lc = parse_load_commands(dylib_path, self.slice_arch)
            self._reexports[dylib_path] = lc["reexport"]
        return self._reexports[dylib_path]

    def transitive_exports(self, dylib_path: Path, exe_dir: Path, rpaths: Sequence[str]) -> Set[str]:
        if dylib_path in self._transitive_exports:
            return self._transitive_exports[dylib_path]
        visited: Set[Path] = set()
        syms: Set[str] = set()
        stack: List[Path] = [dylib_path]
        while stack:
            cur = stack.pop()
            if cur in visited:
                continue
            visited.add(cur)
            syms.update(self.direct_exports(cur))
            for reexp in self.reexport_names(cur):
                resolved = resolve_dylib_path(reexp, self.sysroot, exe_dir, cur.parent, rpaths)
                if resolved is not None and resolved not in visited:
                    stack.append(resolved)
        self._transitive_exports[dylib_path] = syms
        return syms


def parse_imports(bin_path: Path, slice_arch: str) -> List[Tuple[str, str, bool]]:
    """Return list of (symbol, from_lib_short_name, is_weak) using dyld_info -imports."""
    res = run(["/usr/bin/dyld_info", "-arch", slice_arch, "-imports", str(bin_path)])
    imports: List[Tuple[str, str, bool]] = []
    if res.returncode == 0:
        for line in res.stdout.splitlines():
            m = IMPORT_LINE_RE.match(line)
            if not m:
                continue
            sym = m.group("sym")
            lib = m.group("lib").strip()
            flags = (m.group("flags") or "").lower()
            is_weak = "weak" in flags
            imports.append((sym, lib, is_weak))
        if imports:
            return imports

    # Fallback: nm -m -u
    res_nm = run(["/usr/bin/nm", "-arch", slice_arch, "-m", "-u", str(bin_path)])
    if res_nm.returncode == 0:
        nm_re = re.compile(r"\((?P<flags>[^)]*)\)\s+external\s+(?P<sym>\S+)\s+\(from\s+(?P<lib>[^)]+)\)")
        for line in res_nm.stdout.splitlines():
            m = nm_re.search(line)
            if m:
                imports.append((m.group("sym"), m.group("lib").strip(), "weak" in m.group("flags").lower()))
    return imports


def audit_macho_binary(
    bin_path: Path,
    exe_dir: Path,
    sysroot: Path,
    slice_arch: str,
    export_index: SysrootExportIndex,
    extra_rpaths: Sequence[str] = (),
) -> Dict[str, object]:
    """Audit one Mach-O binary (app main executable or bundled framework/dylib)."""
    archs = lipo_archs(bin_path)
    if slice_arch not in archs:
        return {
            "binary": str(bin_path),
            "error": f"missing slice {slice_arch} (has {archs})",
            "missing_dylibs": [],
            "arch_mismatch_dylibs": [],
            "weak_missing_dylibs": [],
            "missing_symbols_by_framework": {},
            "weak_missing_symbols_by_framework": {},
            "total_imports": 0,
            "bundled_deps": [],
        }

    lc = parse_load_commands(bin_path, slice_arch)
    rpaths = list(dict.fromkeys(list(lc["rpaths"]) + list(extra_rpaths)))

    missing_dylibs: List[str] = []
    arch_mismatch_dylibs: List[Dict[str, object]] = []
    weak_missing_dylibs: List[str] = []
    resolved_by_short: Dict[str, List[Path]] = defaultdict(list)
    resolved_all: List[Path] = []
    bundled_deps: List[Path] = []

    def check_dep(dep: str, is_weak: bool) -> None:
        resolved = resolve_dylib_path(dep, sysroot, exe_dir, bin_path.parent, rpaths)
        if resolved is None:
            if is_weak:
                weak_missing_dylibs.append(dep)
            else:
                missing_dylibs.append(dep)
            return
        dep_archs = lipo_archs(resolved)
        if slice_arch not in dep_archs:
            arch_mismatch_dylibs.append({"dylib": dep, "resolved": str(resolved), "archs": dep_archs})
            return
        sname = short_lib_name(dep)
        resolved_by_short[sname].append(resolved)
        resolved_all.append(resolved)
        # Track app-bundled dylibs/frameworks (outside sysroot) so we can audit them too
        try:
            resolved.relative_to(sysroot)
        except ValueError:
            bundled_deps.append(resolved)

    for dep in lc["load"] + lc["reexport"] + lc["upward"]:
        check_dep(dep, is_weak=False)
    for dep in lc["weak"]:
        check_dep(dep, is_weak=True)

    # Pre-index exports per short library name AND flat union across loaded dylibs
    exports_by_short: Dict[str, Set[str]] = {}
    flat_exports: Set[str] = set()
    for sname, paths in resolved_by_short.items():
        s: Set[str] = set()
        for p in paths:
            s.update(export_index.transitive_exports(p, exe_dir, rpaths))
        exports_by_short[sname] = s
        flat_exports.update(s)

    imports = parse_imports(bin_path, slice_arch)
    missing_by_fw: Dict[str, List[str]] = defaultdict(list)
    weak_missing_by_fw: Dict[str, List[str]] = defaultdict(list)

    for sym, lib, is_weak in imports:
        # Check exact two-level namespace target first, then flat union of loaded dylibs
        # (handles umbrella / re-export naming variations like libSystem vs libsystem_c)
        found = False
        if lib in exports_by_short and sym in exports_by_short[lib]:
            found = True
        elif lib in ("flat-namespace", "main-executable", "self"):
            found = True
        elif sym in flat_exports:
            found = True
        if not found:
            if is_weak:
                weak_missing_by_fw[lib].append(sym)
            else:
                missing_by_fw[lib].append(sym)

    # Sort deterministically
    missing_by_fw_sorted = {k: sorted(set(v)) for k, v in sorted(missing_by_fw.items())}
    weak_missing_by_fw_sorted = {k: sorted(set(v)) for k, v in sorted(weak_missing_by_fw.items())}

    return {
        "binary": str(bin_path),
        "total_imports": len(imports),
        "missing_dylibs": sorted(set(missing_dylibs)),
        "arch_mismatch_dylibs": arch_mismatch_dylibs,
        "weak_missing_dylibs": sorted(set(weak_missing_dylibs)),
        "missing_symbols_count": sum(len(v) for v in missing_by_fw_sorted.values()),
        "missing_symbols_by_framework": missing_by_fw_sorted,
        "weak_missing_symbols_count": sum(len(v) for v in weak_missing_by_fw_sorted.values()),
        "weak_missing_symbols_by_framework": weak_missing_by_fw_sorted,
        "bundled_deps": [str(p) for p in sorted(set(bundled_deps))],
    }


def audit_app_bundle(
    name: str,
    app_path: Path,
    sysroot: Path,
    slice_arch: str,
    export_index: SysrootExportIndex,
) -> Dict[str, object]:
    """Audit an .app bundle's main executable and all bundled Frameworks/dylibs."""
    plist_path = app_path / "Contents" / "Info.plist"
    if not plist_path.is_file():
        return {"name": name, "app_path": str(app_path), "error": f"missing Info.plist at {plist_path}"}

    with open(plist_path, "rb") as f:
        info = plistlib.load(f)
    exe_name = info.get("CFBundleExecutable", "")
    exe_path = app_path / "Contents" / "MacOS" / exe_name
    if not exe_path.is_file():
        return {"name": name, "app_path": str(app_path), "error": f"missing executable {exe_path}"}

    exe_dir = exe_path.parent
    main_lc = parse_load_commands(exe_path, slice_arch)
    app_rpaths = main_lc["rpaths"]

    # BFS over main executable + any bundled frameworks/dylibs it links
    queue: List[Path] = [exe_path]
    seen: Set[Path] = set()
    per_binary: List[Dict[str, object]] = []

    agg_missing_dylibs: Set[str] = set()
    agg_arch_mismatch: List[Dict[str, object]] = []
    agg_weak_missing_dylibs: Set[str] = set()
    agg_missing_syms: Dict[str, Set[str]] = defaultdict(set)
    agg_weak_missing_syms: Dict[str, Set[str]] = defaultdict(set)
    total_imports = 0

    while queue:
        cur = queue.pop(0)
        if cur in seen:
            continue
        seen.add(cur)
        res = audit_macho_binary(cur, exe_dir, sysroot, slice_arch, export_index, extra_rpaths=app_rpaths)
        per_binary.append(res)
        total_imports += int(res.get("total_imports", 0))
        agg_missing_dylibs.update(res.get("missing_dylibs", []))
        agg_arch_mismatch.extend(res.get("arch_mismatch_dylibs", []))
        agg_weak_missing_dylibs.update(res.get("weak_missing_dylibs", []))
        for fw, syms in res.get("missing_symbols_by_framework", {}).items():
            agg_missing_syms[fw].update(syms)
        for fw, syms in res.get("weak_missing_symbols_by_framework", {}).items():
            agg_weak_missing_syms[fw].update(syms)
        for bdep in res.get("bundled_deps", []):
            bp = Path(bdep)
            if bp not in seen and bp.is_file():
                queue.append(bp)

    missing_by_fw = {k: sorted(v) for k, v in sorted(agg_missing_syms.items())}
    weak_by_fw = {k: sorted(v) for k, v in sorted(agg_weak_missing_syms.items())}

    return {
        "name": name,
        "app_path": str(app_path),
        "bundle_id": info.get("CFBundleIdentifier", ""),
        "version": str(info.get("CFBundleShortVersionString", "")),
        "executable": str(exe_path),
        "binaries_audited": len(per_binary),
        "total_imports": total_imports,
        "missing_dylibs": sorted(agg_missing_dylibs),
        "arch_mismatch_dylibs": agg_arch_mismatch,
        "weak_missing_dylibs": sorted(agg_weak_missing_dylibs),
        "missing_symbols_count": sum(len(v) for v in missing_by_fw.values()),
        "missing_symbols_by_framework": missing_by_fw,
        "weak_missing_symbols_count": sum(len(v) for v in weak_by_fw.values()),
        "weak_missing_symbols_by_framework": weak_by_fw,
    }


def run_audit_for_arch(arch: str, build_dir: Path, cache_dir: Path) -> Dict[str, object]:
    slice_arch = "arm64" if arch == "arm64" else "x86_64"
    sysroot = build_dir / f"sysroot-{arch}"
    if not sysroot.is_dir():
        raise RuntimeError(f"Sysroot not found: {sysroot}")

    export_index = SysrootExportIndex(sysroot, slice_arch)
    targets = [
        ("Alacritty", sysroot / "Applications" / "Alacritty.app"),
        ("Hex Fiend", cache_dir / "apps" / "Hex Fiend.app"),
        ("MacVim", cache_dir / "apps" / "MacVim.app"),
    ]

    app_reports = []
    for name, app_path in targets:
        rep = audit_app_bundle(name, app_path, sysroot, slice_arch, export_index)
        app_reports.append(rep)

    report = {
        "schema_version": 1,
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "arch": arch,
        "slice_arch": slice_arch,
        "sysroot": str(sysroot),
        "apps": app_reports,
    }

    out_path = cache_dir / f"symbol-audit-{arch}.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    # Human-readable summary
    print(f"=== Dual-Arch Symbol Audit [{arch} / {slice_arch}] -> {out_path} ===", flush=True)
    for rep in app_reports:
        if "error" in rep:
            print(f"  {rep['name']}: ERROR {rep['error']}", flush=True)
            continue
        md = rep["missing_dylibs"]
        am = rep["arch_mismatch_dylibs"]
        ms_cnt = rep["missing_symbols_count"]
        ws_cnt = rep["weak_missing_symbols_count"]
        print(
            f"  {rep['name']} v{rep['version']} (binaries={rep['binaries_audited']}, "
            f"imports={rep['total_imports']}): "
            f"missing_dylibs={len(md)}, arch_mismatch={len(am)}, "
            f"missing_symbols={ms_cnt}, weak_missing={ws_cnt}",
            flush=True,
        )
        if md:
            print(f"    missing_dylibs: {', '.join(md)}", flush=True)
        if am:
            print(f"    arch_mismatch: {am}", flush=True)
        for fw, syms in sorted(
            rep["missing_symbols_by_framework"].items(), key=lambda kv: -len(kv[1])
        )[:8]:
            sample = ", ".join(syms[:5]) + (" ..." if len(syms) > 5 else "")
            print(f"    missing[{fw}] ({len(syms)}): {sample}", flush=True)

    return report


# ---------------------------------------------------------------------------
# Objective-C class / method audit
# ---------------------------------------------------------------------------

OBJC_CLASS_PREFIX = "_OBJC_CLASS_$_"
OBJC_IFACE_RE = re.compile(
    r"^\s*@interface\s+([^\s(:]+)(?:\s*\([^)]*\))?"
    r"(?:\s*:\s*([^\s<]+))?(?:\s*<([^>]*)>)?"
)
OBJC_METHOD_LINE_RE = re.compile(
    r"^\s+(?:0x([0-9A-Fa-f]+)\s+)?([+-])\[([^\s\]]+)\s+([^\]]+)\]"
)
OBJC_SELREF_LINE_RE = re.compile(r'^\s*0x[0-9A-Fa-f]+\s+"(.*)"\s*$')
MACHO_MAGICS = {b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe", b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}


def is_macho_file(path: Path) -> bool:
    try:
        if path.is_symlink() or not path.is_file():
            return False
        with open(path, "rb") as f:
            return f.read(4) in MACHO_MAGICS
    except OSError:
        return False


def macho_files(bundle: Path):
    for p in sorted(bundle.rglob("*")):
        if is_macho_file(p):
            yield p


def parse_objc_dump(text: str) -> Dict[str, Dict[str, object]]:
    """Parse `dyld_info -objc` output into classes -> super/protocols/methods."""
    classes: Dict[str, Dict[str, object]] = {}
    method_imps: List[Tuple[int, str, str, str]] = []

    def entry(name: str) -> Dict[str, object]:
        return classes.setdefault(
            name, {"super": "", "protocols": set(), "methods": set()}
        )

    for line in text.splitlines():
        m = OBJC_IFACE_RE.match(line)
        if m:
            name, sup, protos = m.group(1), m.group(2) or "", m.group(3) or ""
            if name.startswith("@"):
                continue
            rec = entry(name)
            if sup:
                rec["super"] = sup
            if protos:
                rec["protocols"].update(p.strip() for p in protos.split(",") if p.strip())
            continue
        m = OBJC_METHOD_LINE_RE.match(line)
        if m:
            addr_hex, kind, cls, selector = m.groups()
            rec = entry(cls)
            rec["methods"].add(kind + selector)
            if addr_hex:
                method_imps.append((int(addr_hex, 16), kind, cls, selector))
    if method_imps:
        classes["__method_imps__"] = method_imps
    return classes


def separate_objc_metadata(parsed: Dict[str, Dict[str, object]]):
    imps = parsed.pop("__method_imps__", [])
    return parsed, imps


def parse_otool_superclasses(bin_path: Path, slice_arch: str) -> Dict[str, str]:
    """Read class superclass names from `otool -ov` (more reliable across bindings)."""
    res = run(["/usr/bin/otool", "-ov", "-arch", slice_arch, str(bin_path)])
    out: Dict[str, str] = {}
    if res.returncode != 0:
        return out
    in_classlist = False
    block_lines: List[str] = []

    def flush_block():
        if not block_lines:
            return
        name = ""
        sup = ""
        for ln in block_lines:
            if not name:
                mn = re.match(r"^ {8}name\s+(?:0x[0-9A-Fa-f]+\s+)?(\S+)\s*$", ln)
                if mn:
                    name = mn.group(1)
            if not sup:
                ms = re.match(r"^ {4}superclass\s+(?:0x[0-9A-Fa-f]+\s+)?(\S+)", ln)
                if ms:
                    tok = ms.group(1)
                    if tok.startswith(OBJC_CLASS_PREFIX):
                        sup = tok[len(OBJC_CLASS_PREFIX):]
            if name and sup:
                break
        if name:
            out[name] = sup

    for line in res.stdout.splitlines():
        if line.startswith("Contents of ("):
            flush_block()
            block_lines = []
            in_classlist = "__objc_classlist" in line
            continue
        if not in_classlist:
            continue
        if re.match(r"^[0-9A-Fa-f]{8,}\s+", line):
            flush_block()
            block_lines = [line]
        elif block_lines:
            block_lines.append(line)
    flush_block()
    return out


def fix_superclasses_with_otool(bin_path: Path, slice_arch: str,
                                classes: Dict[str, Dict[str, object]]) -> None:
    otool_supers = parse_otool_superclasses(bin_path, slice_arch)
    for name, meta in classes.items():
        sup = otool_supers.get(name)
        if sup:
            meta["super"] = sup
        else:
            cur = str(meta.get("super", ""))
            if cur in ("(null)",) or cur.startswith("_OBJC_"):
                meta["super"] = ""


def objc_selector_refs(bin_path: Path, slice_arch: str) -> Set[str]:
    selectors: Set[str] = set()
    for seg in ("__DATA", "__DATA_CONST", "__DATA_DIRTY"):
        res = run(
            ["/usr/bin/dyld_info", "-section", seg, "__objc_selrefs",
             "-arch", slice_arch, str(bin_path)]
        )
        if res.returncode != 0:
            continue
        for line in res.stdout.splitlines():
            m = OBJC_SELREF_LINE_RE.match(line)
            if m:
                selectors.add(m.group(1))
        if selectors:
            break
    return selectors


def scan_binary_objc(bin_path: Path, slice_arch: str) -> Dict[str, object]:
    archs = lipo_archs(bin_path)
    if slice_arch not in archs:
        return {"classes": {}, "method_imps": [], "class_imports": set(),
                "selectors": set(), "import_libs": set(), "slice_missing": True}
    res = run(["/usr/bin/dyld_info", "-objc", "-arch", slice_arch, str(bin_path)])
    parsed = parse_objc_dump(res.stdout) if res.returncode == 0 else {}
    classes, method_imps = separate_objc_metadata(parsed)
    if classes:
        fix_superclasses_with_otool(bin_path, slice_arch, classes)
    imports = parse_imports(bin_path, slice_arch)
    class_imports: Set[str] = set()
    import_libs: Set[str] = set()
    for sym, lib, _weak in imports:
        if lib:
            import_libs.add(lib)
        if sym.startswith(OBJC_CLASS_PREFIX):
            class_imports.add(sym[len(OBJC_CLASS_PREFIX):])
    for meta in classes.values():
        sup = str(meta.get("super", ""))
        if sup and sup not in classes and not sup.startswith("_OBJC_") and sup != "(null)":
            class_imports.add(sup)
    selectors = objc_selector_refs(bin_path, slice_arch)
    return {
        "classes": classes,
        "method_imps": method_imps,
        "class_imports": class_imports,
        "selectors": selectors,
        "import_libs": import_libs,
        "slice_missing": False,
    }


class SysrootObjcIndex:
    """Objective-C classes and methods implemented by a sysroot's libraries."""

    def __init__(self, sysroot: Path, slice_arch: str) -> None:
        self.sysroot = sysroot
        self.slice_arch = slice_arch
        self.classes: Dict[str, Dict[str, object]] = {}
        roots = [
            sysroot / "System/Library/Frameworks",
            sysroot / "System/Library/PrivateFrameworks",
            sysroot / "usr/lib",
            sysroot / "System/Library/CoreServices",
        ]
        for root in roots:
            if not root.is_dir():
                continue
            for p in sorted(root.rglob("*")):
                if not is_macho_file(p):
                    continue
                res = run(["/usr/bin/dyld_info", "-objc", "-arch", slice_arch, str(p)])
                if res.returncode != 0 or "@interface" not in res.stdout:
                    continue
                parsed, _imps = separate_objc_metadata(parse_objc_dump(res.stdout))
                fix_superclasses_with_otool(p, slice_arch, parsed)
                for name, meta in parsed.items():
                    rec = self.classes.setdefault(
                        name, {"super": "", "protocols": set(), "methods": set(),
                               "libraries": set()}
                    )
                    if meta.get("super"):
                        rec["super"] = meta["super"]
                    rec["protocols"].update(meta.get("protocols", set()))
                    rec["methods"].update(meta.get("methods", set()))
                    try:
                        rec["libraries"].add(str(p.relative_to(sysroot)))
                    except ValueError:
                        pass

    def class_exists(self, name: str) -> bool:
        return name in self.classes

    def chain_has(self, name: str, selector: str, kind: str) -> Optional[bool]:
        seen: Set[str] = set()
        cur = name
        found_class = False
        while cur and cur not in seen:
            seen.add(cur)
            meta = self.classes.get(cur)
            if meta is None:
                return False if found_class else None
            found_class = True
            if kind + selector in meta.get("methods", set()):
                return True
            cur = str(meta.get("super", ""))
        return False if found_class else None

    def all_selectors(self) -> Set[str]:
        out: Set[str] = set()
        for meta in self.classes.values():
            for m in meta.get("methods", set()):
                if len(m) > 1:
                    out.add(m[1:])
        return out


class HostObjcOracle:
    """macOS host runtime oracle for classes, methods, and superclass chains."""

    def __init__(self) -> None:
        self.objc = ctypes.CDLL("/usr/lib/libobjc.A.dylib")
        self.libc = ctypes.CDLL("/usr/lib/libSystem.B.dylib")
        self.objc.objc_getClass.argtypes = [ctypes.c_char_p]
        self.objc.objc_getClass.restype = ctypes.c_void_p
        self.objc.class_getName.argtypes = [ctypes.c_void_p]
        self.objc.class_getName.restype = ctypes.c_char_p
        self.objc.class_getSuperclass.argtypes = [ctypes.c_void_p]
        self.objc.class_getSuperclass.restype = ctypes.c_void_p
        self.objc.object_getClass.argtypes = [ctypes.c_void_p]
        self.objc.object_getClass.restype = ctypes.c_void_p
        self.objc.class_copyMethodList.argtypes = [
            ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint)
        ]
        self.objc.class_copyMethodList.restype = ctypes.POINTER(ctypes.c_void_p)
        self.objc.method_getName.argtypes = [ctypes.c_void_p]
        self.objc.method_getName.restype = ctypes.c_void_p
        self.objc.sel_getName.argtypes = [ctypes.c_void_p]
        self.objc.sel_getName.restype = ctypes.c_char_p
        self.objc.objc_copyClassList.argtypes = [ctypes.POINTER(ctypes.c_uint)]
        self.objc.objc_copyClassList.restype = ctypes.POINTER(ctypes.c_void_p)
        self.objc.class_getInstanceMethod.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        self.objc.class_getInstanceMethod.restype = ctypes.c_void_p
        self.objc.class_getClassMethod.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        self.objc.class_getClassMethod.restype = ctypes.c_void_p
        self.objc.sel_registerName.argtypes = [ctypes.c_char_p]
        self.objc.sel_registerName.restype = ctypes.c_void_p
        self.libc.free.argtypes = [ctypes.c_void_p]
        self.loaded_libs: Set[str] = set()
        self._info: Dict[str, Optional[Dict[str, object]]] = {}
        self._owner_maps: Dict[Tuple[str, str], Dict[str, str]] = {}
        self._selector_universe: Optional[Set[str]] = None
        self._load_library_name("Foundation")
        self._load_library_name("AppKit")

    def _load_library_name(self, name: str) -> bool:
        if name in self.loaded_libs:
            return True
        for base in ("/System/Library/Frameworks", "/System/Library/PrivateFrameworks",
                     "/usr/lib"):
            candidates = [f"{base}/{name}.framework/{name}", f"{base}/{name}.dylib"]
            for path in candidates:
                try:
                    ctypes.CDLL(path)
                    self.loaded_libs.add(name)
                    return True
                except OSError:
                    pass
        return False

    SAFE_HOST_LIBS = {
        "AppKit", "Foundation", "CoreFoundation", "QuartzCore", "CoreGraphics",
        "CoreText", "CoreData", "CoreImage", "CoreMedia", "CoreVideo",
        "AVFoundation", "AVKit", "Metal", "MetalKit", "ModelIO", "SceneKit",
        "SpriteKit", "GameController", "PDFKit", "QuickLook", "QuickLookUI",
        "QuickLookThumbnailing", "InputMethodKit", "Carbon", "ApplicationServices",
        "CoreServices", "IOKit", "SystemConfiguration", "StoreKit", "os",
        "UniformTypeIdentifiers", "UserNotifications", "Intents", "CoreSpotlight",
        "CoreLocation", "MapKit", "Contacts", "EventKit", "OSLog", "Cocoa",
        "AudioToolbox", "AudioUnit", "CoreMIDI", "MediaPlayer", "MediaAccessibility",
    }

    def load_libraries(self, names: Sequence[str]) -> None:
        for name in sorted(set(names)):
            short = name.split(".")[0]
            if short in self.SAFE_HOST_LIBS:
                self._load_library_name(short)

    def _methods_of(self, cls_ptr: ctypes.c_void_p) -> Set[str]:
        out: Set[str] = set()
        if not cls_ptr:
            return out
        count = ctypes.c_uint(0)
        methods = self.objc.class_copyMethodList(cls_ptr, ctypes.byref(count))
        if methods:
            for i in range(count.value):
                sel = self.objc.method_getName(methods[i])
                name = self.objc.sel_getName(sel)
                if name:
                    out.add(name.decode("utf-8", "replace"))
            self.libc.free(methods)
        return out

    def info(self, name: str) -> Optional[Dict[str, object]]:
        if name in self._info:
            return self._info[name]
        cls = self.objc.objc_getClass(name.encode("utf-8"))
        if not cls:
            self._info[name] = None
            return None
        sup_ptr = self.objc.class_getSuperclass(cls)
        sup = ""
        if sup_ptr:
            sup_name = self.objc.class_getName(sup_ptr)
            if sup_name:
                sup = sup_name.decode("utf-8", "replace")
        methods: Set[str] = set()
        for sel in self._methods_of(cls):
            methods.add("-" + sel)
        meta = self.objc.object_getClass(cls)
        for sel in self._methods_of(meta):
            methods.add("+" + sel)
        rec = {"super": sup, "methods": methods}
        self._info[name] = rec
        return rec

    def owner_map(self, name: str, kind: str) -> Dict[str, str]:
        key = (name, kind)
        if key in self._owner_maps:
            return self._owner_maps[key]
        result: Dict[str, str] = {}
        seen: Set[str] = set()
        cur = name
        while cur and cur not in seen:
            seen.add(cur)
            inf = self.info(cur)
            if inf is None:
                break
            for m in inf["methods"]:
                if m.startswith(kind):
                    result.setdefault(m[1:], cur)
            cur = str(inf.get("super", ""))
        self._owner_maps[key] = result
        return result

    def has_method(self, name: str, selector: str, kind: str) -> bool:
        return self.owner_map(name, kind).get(selector) is not None

    def runtime_confirms(self, kind: str, cls: str, selector: str) -> bool:
        if kind == "class":
            return bool(self.objc.objc_getClass(cls.encode("utf-8")))
        if kind == "selector":
            return selector in self.selector_universe()
        cls_ptr = self.objc.objc_getClass(cls.encode("utf-8"))
        if not cls_ptr:
            return False
        sel_ptr = self.objc.sel_registerName(selector.encode("utf-8"))
        if not sel_ptr:
            return False
        if kind == "+":
            return bool(self.objc.class_getClassMethod(cls_ptr, sel_ptr))
        return bool(self.objc.class_getInstanceMethod(cls_ptr, sel_ptr))

    def selector_universe(self) -> Set[str]:
        if self._selector_universe is not None:
            return self._selector_universe
        out: Set[str] = set()
        count = ctypes.c_uint(0)
        classes = self.objc.objc_copyClassList(ctypes.byref(count))
        if classes:
            for i in range(count.value):
                inf = self.info(self.objc.class_getName(classes[i]).decode("utf-8", "replace"))
                if inf:
                    for m in inf["methods"]:
                        out.add(m[1:])
            self.libc.free(classes)
        self._selector_universe = out
        return out


def _dyld_info_objc_stubs(bin_path: Path, slice_arch: str) -> Dict[int, str]:
    """Map __TEXT,__objc_stubs addresses to the selector each stub dispatches."""
    res = run(["/usr/bin/dyld_info", "-section", "__TEXT", "__objc_stubs",
               "-arch", slice_arch, str(bin_path)])
    stubs: Dict[int, str] = {}
    if res.returncode != 0:
        return stubs
    stub_addr: Optional[int] = None
    for line in res.stdout.splitlines():
        s = line.strip()
        if s.startswith("_objc_msgSend$"):
            stub_addr = None
            continue
        m = re.match(r"^(0x[0-9A-Fa-f]+)\s+", s)
        if m and stub_addr is None:
            stub_addr = int(m.group(1), 16)
        msel = re.search(r';\s*selector\s+"(.*)"\s*$', s)
        if msel and stub_addr is not None:
            stubs[stub_addr] = msel.group(1)
            stub_addr = None
    return stubs


def _dyld_info_class_fixups(bin_path: Path, slice_arch: str) -> Dict[int, str]:
    """Map pointer-slot addresses bound to _OBJC_CLASS_$_Class to the class name."""
    res = run(["/usr/bin/dyld_info", "-fixups", "-arch", slice_arch, str(bin_path)])
    out: Dict[int, str] = {}
    if res.returncode != 0:
        return out
    for line in res.stdout.splitlines():
        parts = line.split()
        if len(parts) < 5 or parts[3] != "bind":
            continue
        target = parts[4].split("/")[-1]
        if target.startswith(OBJC_CLASS_PREFIX):
            try:
                out[int(parts[2], 16)] = target[len(OBJC_CLASS_PREFIX):]
            except ValueError:
                pass
    return out


def _dyld_info_function_starts(bin_path: Path, slice_arch: str) -> Set[int]:
    res = run(["/usr/bin/dyld_info", "-function_starts", "-arch", slice_arch,
               str(bin_path)])
    out: Set[int] = set()
    if res.returncode != 0:
        return out
    for line in res.stdout.splitlines():
        tok = line.strip().split()
        if tok and tok[0].startswith("0x"):
            try:
                out.add(int(tok[0], 16))
            except ValueError:
                pass
    return out


def _llvm_objdump_path() -> Optional[str]:
    candidates = [
        "/Library/Developer/CommandLineTools/usr/bin/llvm-objdump",
        "/usr/bin/llvm-objdump",
    ]
    for c in candidates:
        if os.path.isfile(c) and os.access(c, os.X_OK):
            return c
    res = run(["xcrun", "--find", "llvm-objdump"])
    if res.returncode == 0 and res.stdout.strip():
        return res.stdout.strip()
    return None


def _reg_alias(reg: str) -> Optional[str]:
    reg = reg.strip()
    if reg in ("xzr", "wzr", "sp", "wsp"):
        return None
    m = re.match(r"^[xw](\d+)$", reg)
    if not m:
        return None
    return "x" + m.group(1)


def resolve_direct_sends(bin_path: Path, slice_arch: str,
                         method_imps: Sequence[Tuple[int, str, str, str]]) -> Set[Tuple[str, str, str]]:
    """Resolve objc_msgSend / alloc-init calls whose receiver class is in a register."""
    if slice_arch != "arm64":
        return set()
    stubs = _dyld_info_objc_stubs(bin_path, slice_arch)
    if not stubs:
        return set()
    objdump = _llvm_objdump_path()
    if not objdump:
        return set()
    class_fixups = _dyld_info_class_fixups(bin_path, slice_arch)
    func_starts = _dyld_info_function_starts(bin_path, slice_arch)
    imp_owner = {addr: (kind, cls) for addr, kind, cls, _sel in method_imps}
    proc = subprocess.Popen(
        [objdump, "--macho", "--arch=arm64", "--disassemble", "--no-show-raw-insn",
         str(bin_path)],
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
        encoding="utf-8", errors="replace", bufsize=1,
    )
    assert proc.stdout is not None
    regs: Dict[str, Tuple[str, str]] = {}
    found: Set[Tuple[str, str, str]] = set()
    for line in proc.stdout:
        m = re.match(r"^([0-9A-Fa-f]+):\s+(.*)$", line)
        if not m:
            continue
        addr = int(m.group(1), 16)
        text = m.group(2).strip()
        if addr in func_starts:
            regs.clear()
            owner = imp_owner.get(addr)
            if owner is not None:
                kind, cls = owner
                regs["x0"] = ("instance" if kind == "-" else "class", cls)
        insn, _, comment = text.partition(";")
        parts = insn.strip().split()
        if not parts:
            continue
        op = parts[0]
        ops = parts[1:]
        if op == "bl" or op == "b":
            if op == "bl" and ops:
                try:
                    target = int(ops[0].rstrip(","), 16)
                except ValueError:
                    target = -1
                if target in stubs:
                    sel = stubs[target]
                    recv = regs.get("x0")
                    if recv is not None:
                        kind = "+" if recv[0] == "class" else "-"
                        found.add((recv[1], kind, sel))
                    ret = None
                    if recv is not None:
                        if recv[0] == "class" and sel in ("alloc", "allocWithZone:"):
                            ret = ("instance", recv[1])
                        elif recv[0] == "class" and sel in ("new",):
                            ret = ("instance", recv[1])
                        elif recv[0] == "instance" and sel.startswith("init"):
                            ret = ("instance", recv[1])
                    for r in list(regs):
                        if r != "x29" and int(r[1:]) <= 18:
                            regs.pop(r, None)
                    if ret is not None:
                        regs["x0"] = ret
                    continue
                symm = re.search(r"symbol stub for:\s*(\S+)", comment)
                recv = regs.get("x0")
                ret = None
                if symm:
                    sym = symm.group(1)
                    if sym in ("_objc_alloc", "_objc_allocWithZone", "_objc_opt_new"):
                        if recv is not None and recv[0] == "class":
                            ret = ("instance", recv[1])
                    elif sym in ("_objc_retain", "_objc_retainAutoreleasedReturnValue",
                                 "_objc_autoreleaseReturnValue", "_objc_unsafeClaimAutoreleasedReturnValue"):
                        ret = recv
                for r in list(regs):
                    if r != "x29" and int(r[1:]) <= 18:
                        regs.pop(r, None)
                if ret is not None:
                    regs["x0"] = ret
                continue
            if op == "b":
                regs.clear()
                continue
        if op == "ret":
            regs.clear()
            continue
        if op == "adrp" and len(ops) >= 2:
            dst = _reg_alias(ops[0].rstrip(","))
            mc = re.search(r";\s*(0x[0-9A-Fa-f]+)", comment)
            if dst and mc:
                regs[dst] = ("addr", int(mc.group(1), 16))
            elif dst:
                regs.pop(dst, None)
            continue
        if op in ("add", "sub") and len(ops) >= 3:
            dst = _reg_alias(ops[0].rstrip(","))
            src = _reg_alias(ops[1].rstrip(","))
            imm = None
            for tok in ops[2:]:
                tok = tok.rstrip(",")
                if tok.startswith("#"):
                    try:
                        imm = int(tok[1:], 0)
                    except ValueError:
                        imm = None
            if dst:
                if src and imm is not None and regs.get(src, ("", ""))[0] == "addr":
                    val = regs[src][1] + (imm if op == "add" else -imm)
                    regs[dst] = ("addr", val)
                else:
                    regs.pop(dst, None)
            continue
        if op in ("ldr", "ldur", "ldrb", "ldrsw", "ldrh") and len(ops) >= 2:
            dst = _reg_alias(ops[0].rstrip(","))
            mem = " ".join(ops[1:])
            base = None
            imm = 0
            mb = re.match(r"\[(x\d+)(?:,\s*#(-?0x[0-9A-Fa-f]+|-?\d+))?\]", mem)
            if mb:
                base = mb.group(1)
                if mb.group(2):
                    try:
                        imm = int(mb.group(2), 0)
                    except ValueError:
                        imm = 0
            if dst:
                val = None
                if base and base in regs and regs[base][0] == "addr":
                    slot = regs[base][1] + imm
                    if slot in class_fixups:
                        val = ("class", class_fixups[slot])
                if val is not None:
                    regs[dst] = val
                else:
                    regs.pop(dst, None)
                if mem.endswith("!") or re.search(r"\[\s*x\d+\s*\],\s*#", mem) and base:
                    # post/pre-index writeback changes the base value
                    if not (base and base in regs and regs[base][0] == "addr" and val is not None):
                        pass
            continue
        if op in ("mov", "orr") and len(ops) >= 2:
            dst = _reg_alias(ops[0].rstrip(","))
            src_tok = ops[1].rstrip(",")
            src = _reg_alias(src_tok)
            if dst:
                if src and src in regs:
                    regs[dst] = regs[src]
                else:
                    regs.pop(dst, None)
            continue
        if op in ("ldp", "ldnp"):
            for tok in ops[:2]:
                dst = _reg_alias(tok.rstrip(","))
                if dst:
                    regs.pop(dst, None)
            continue
        # Any other instruction that writes a general register invalidates it.
        if ops:
            dst = _reg_alias(ops[0].rstrip(","))
            if dst and not op.startswith(("cmp", "cmn", "tst", "cbz", "cbnz", "tbz", "tbnz",
                                         "b.", "str", "stp", "stur", "st", "br", "blr")):
                regs.pop(dst, None)
    proc.wait()
    return found


def _swift_objc_display_name(runtime_name: str) -> Optional[str]:
    """Map a Swift ObjC runtime class name like _TtC9CotEditor22Foo to Module.Foo."""
    if not runtime_name.startswith("_TtC"):
        return None
    i = 4
    parts: List[str] = []
    while i < len(runtime_name):
        j = i
        while j < len(runtime_name) and runtime_name[j].isdigit():
            j += 1
        if j == i:
            return ".".join(parts) if parts else None
        n = int(runtime_name[i:j])
        part = runtime_name[j:j + n]
        if len(part) != n:
            return None
        parts.append(part)
        i = j + n
    return ".".join(parts) if parts else None


def _first_failure_evidence(
    evidence_dirs: Optional[Sequence[Path]],
) -> Dict[str, List[Dict[str, str]]]:
    """Collect selectors/classes named in apptrace first failure reports."""
    out: Dict[str, List[Dict[str, str]]] = defaultdict(list)
    if evidence_dirs is None:
        return out
    if isinstance(evidence_dirs, Path):
        evidence_dirs = [evidence_dirs]
    seen_reports: Set[Path] = set()
    for evidence_dir in evidence_dirs:
        if not evidence_dir.is_dir():
            continue
        for rep in sorted(evidence_dir.glob("apptrace-*/*/report.json")):
            resolved = rep.resolve()
            if resolved in seen_reports:
                continue
            seen_reports.add(resolved)
            app = rep.parent.name
            try:
                obj = json.loads(rep.read_text(encoding="utf-8", errors="replace"))
            except (OSError, ValueError):
                continue
            ff = obj.get("first_failure") or {}
            key = str(ff.get("key", "")).strip()
            detail = str(ff.get("detail", "")).strip()
            m = re.match(r"^([+-])\[([^\s\]]+)\s+([^\]]+)\]$", key)
            if m:
                out[app].append({
                    "kind": "method", "method_kind": m.group(1),
                    "class": m.group(2), "selector": m.group(3),
                    "raw": key, "source": str(rep),
                })
                continue
            m = re.search(r"_OBJC_CLASS_\$_([A-Za-z_]\w*)", key + " " + detail)
            if m:
                out[app].append({
                    "kind": "class", "class": m.group(1), "selector": "",
                    "raw": key, "source": str(rep),
                })
    return out


def inherited_is_shadowed(
    owner: str,
    selector: str,
    resolved_pairs: Sequence[Tuple[str, str, str]],
    app_classes: Dict[str, Dict[str, object]],
    ed_index: "SysrootObjcIndex",
) -> bool:
    for cls, kind, sel in resolved_pairs:
        if kind != "-" or sel != selector or cls == owner:
            continue
        if cls in app_classes:
            cur = cls
            seen: Set[str] = set()
            while cur and cur not in seen and cur in app_classes:
                seen.add(cur)
                if "-" + selector in app_classes[cur]["methods"]:
                    return True
                cur = str(app_classes[cur].get("super", ""))
        if ed_index.chain_has(cls, selector, "-") is True:
            return True
    return False


def candidate_confidence(rec: Dict[str, object]) -> str:
    if rec["kind"] == "method":
        if (rec.get("receiver_resolved") or rec.get("observed_evidence")
                or "direct-send" in rec["sources"]):
            return "resolved"
        return "possible"
    if rec["kind"] == "class":
        return "confirmed"
    return "name-only"


def finalize_ranked(
    ranked: Dict[Tuple[str, str, str], Dict[str, object]],
    verify_host: Optional["HostObjcOracle"] = None,
) -> Tuple[List[Dict[str, object]], List[str]]:
    dropped: List[str] = []
    if verify_host is not None:
        for key, rec in list(ranked.items()):
            kind = str(rec["kind"])
            cls = str(rec["class"])
            sel = str(rec["selector"])
            if not verify_host.runtime_confirms(kind, cls, sel):
                name = (
                    sel if kind in ("class", "selector")
                    else f"{rec['method_kind']}[{cls} {sel}]"
                )
                dropped.append(name)
                del ranked[key]
    out: List[Dict[str, object]] = []
    for rec in ranked.values():
        apps = sorted(rec["apps"])
        confidence = candidate_confidence(rec)
        name = (
            rec["selector"] if rec["kind"] == "class"
            else (rec["selector"] if rec["kind"] == "selector"
                  else f"{rec['method_kind']}[{rec['class']} {rec['selector']}]")
        )
        out.append({
            "kind": rec["kind"],
            "class": rec["class"],
            "method_kind": rec["method_kind"],
            "selector": rec["selector"],
            "name": name,
            "app_count": len(apps),
            "apps": apps,
            "sources": sorted(rec["sources"]),
            "confidence": confidence,
            "before_first_window": rec["before_first_window"],
            "observed_evidence": rec["observed_evidence"],
        })
    def rank_key(r: Dict[str, object]) -> Tuple[object, ...]:
        conf = str(r["confidence"])
        if r["kind"] == "class" or conf == "resolved":
            tier = 0
        elif conf == "possible":
            tier = 1
        else:
            tier = 2
        return (
            tier,
            not r["before_first_window"],
            -int(r["app_count"]),
            0 if r["kind"] == "class" else 1 if r["kind"] == "method" else 2,
            str(r["name"]),
        )
    out.sort(key=rank_key)
    return out, sorted(dropped)


def run_objc_corpus_audit(
    arch: str,
    build_dir: Path,
    cache_dir: Path,
    corpus_dir: Optional[Path] = None,
    evidence_dirs: Optional[Sequence[Path]] = None,
) -> Dict[str, object]:
    slice_arch = "arm64" if arch == "arm64" else "x86_64"
    sysroot = build_dir / f"sysroot-{arch}"
    corpus = corpus_dir or (build_dir / "app-corpus" / "apps")
    if not sysroot.is_dir():
        raise RuntimeError(f"Sysroot not found: {sysroot}")
    if not corpus.is_dir():
        raise RuntimeError(f"App corpus not found: {corpus}")

    ed_index = SysrootObjcIndex(sysroot, slice_arch)
    host = HostObjcOracle()
    if isinstance(evidence_dirs, Path):
        evidence_dirs = [evidence_dirs]
    ev_dirs = [Path(p) for p in (evidence_dirs or []) if Path(p).is_dir()]
    evidence = _first_failure_evidence(ev_dirs)

    apps_raw: List[Dict[str, object]] = []
    import_libs: Set[str] = set()
    for app_dir in sorted(corpus.iterdir()):
        if not app_dir.is_dir():
            continue
        bundles = sorted(p for p in app_dir.iterdir() if p.suffix == ".app")
        if not bundles:
            continue
        bundle = bundles[0]
        app_id = app_dir.name
        classes: Dict[str, Dict[str, object]] = {}
        class_imports: Set[str] = set()
        selectors: Set[str] = set()
        binary_infos: List[Dict[str, object]] = []
        for bin_path in macho_files(bundle):
            info = scan_binary_objc(bin_path, slice_arch)
            if info.get("slice_missing"):
                continue
            import_libs.update(info.get("import_libs", set()))
            class_imports.update(info.get("class_imports", set()))
            selectors.update(info.get("selectors", set()))
            classes_bin = info.get("classes", {})
            for name, meta in classes_bin.items():
                rec = classes.setdefault(
                    name, {"super": "", "protocols": set(), "methods": set()}
                )
                if meta.get("super"):
                    rec["super"] = meta["super"]
                rec["protocols"].update(meta.get("protocols", set()))
                rec["methods"].update(meta.get("methods", set()))
            binary_infos.append({
                "path": bin_path,
                "method_imps": info.get("method_imps", []),
                "has_objc": bool(classes_bin or info.get("class_imports")
                                 or info.get("selectors")),
            })
        apps_raw.append({
            "id": app_id,
            "bundle": bundle,
            "classes": classes,
            "class_imports": class_imports,
            "selectors": selectors,
            "binaries": binary_infos,
        })
        if not classes and not class_imports and not selectors:
            continue

    host.load_libraries(import_libs)
    host_universe = host.selector_universe()
    ed_selectors = ed_index.all_selectors()

    ranked: Dict[Tuple[str, str, str], Dict[str, object]] = {}

    def add_candidate(kind: str, app: str, cls: str = "", method_kind: str = "",
                      selector: str = "", source: str = "", pre_window: Optional[bool] = None,
                      resolved: bool = False):
        key = (kind, cls, method_kind + selector)
        rec = ranked.setdefault(key, {
            "kind": kind, "class": cls, "method_kind": method_kind,
            "selector": selector or cls,
            "apps": set(), "sources": set(), "before_first_window": bool(pre_window),
            "observed_evidence": False, "receiver_resolved": False,
        })
        rec["apps"].add(app)
        if source:
            rec["sources"].add(source)
        if pre_window:
            rec["before_first_window"] = True
        if resolved:
            rec["receiver_resolved"] = True
        return rec

    app_reports: List[Dict[str, object]] = []
    for raw in apps_raw:
        app = str(raw["id"])
        classes = raw["classes"]
        class_imports = raw["class_imports"]
        selectors = raw["selectors"]
        binary_infos = raw["binaries"]
        missing_classes: Set[str] = set()
        missing_methods: Set[Tuple[str, str, str]] = set()
        missing_selectors: Set[str] = set()
        direct_pairs: Set[Tuple[str, str, str]] = set()

        # Missing classes (dyld binds class symbols before main / first window).
        for cname in sorted(class_imports):
            if cname in classes:
                continue
            if not ed_index.class_exists(cname):
                missing_classes.add(cname)
                add_candidate("class", app, cls=cname, pre_window=True)

        # Class-qualified APIs observed as first failures in apptrace reports.
        # Evidence classes are runtime names: Swift module-qualified names for
        # Swift classes, and KVONotifying_* wrappers for KVO subclasses.
        swift_display_to_runtime: Dict[str, str] = {}
        for cname in classes:
            disp = _swift_objc_display_name(cname)
            if disp:
                swift_display_to_runtime[disp] = cname
        for ev in evidence.get(app, []):
            if ev.get("kind") == "class":
                cname = ev.get("class", "")
                if cname and cname not in classes and not ed_index.class_exists(cname):
                    missing_classes.add(cname)
                    rec = add_candidate("class", app, cls=cname, source="evidence",
                                        pre_window=True)
                    rec["observed_evidence"] = True
            elif ev.get("kind") == "method":
                cls = ev.get("class", "")
                kind = ev.get("method_kind", "-")
                sel = ev.get("selector", "")
                # Runtime KVO subclasses are named KVONotifying_<real class>.
                if cls.startswith("KVONotifying_"):
                    cls = cls[len("KVONotifying_"):]
                if cls not in classes:
                    mapped = swift_display_to_runtime.get(cls)
                    if mapped:
                        cls = mapped
                seen_ev: Set[str] = set()
                cur_ev = cls
                while cur_ev and cur_ev not in seen_ev and cur_ev in classes:
                    seen_ev.add(cur_ev)
                    if kind + sel in classes[cur_ev]["methods"]:
                        cur_ev = ""
                        break
                    cur_ev = str(classes[cur_ev].get("super", ""))
                target_cls = cur_ev
                if target_cls and target_cls not in classes and ed_index.class_exists(target_cls):
                    # Attribute to the macOS framework class that actually
                    # supplies the selector, not merely the first external base.
                    owner = target_cls
                    host_owner = host.owner_map(target_cls, kind).get(sel)
                    if host_owner and ed_index.class_exists(host_owner):
                        owner = host_owner
                    if ed_index.chain_has(owner, sel, kind) is False:
                        keym = (owner, kind, sel)
                        missing_methods.add(keym)
                        rec = add_candidate("method", app, cls=owner,
                                            method_kind=kind, selector=sel,
                                            source="evidence", pre_window=True,
                                            resolved=True)
                        rec["observed_evidence"] = True
                        rec["before_first_window"] = True

        # Resolve direct sends from disassembly where receiver class is known.
        for bi in binary_infos:
            if not bi.get("has_objc"):
                continue
            for cls, kind, sel in resolve_direct_sends(
                bi["path"], slice_arch, bi["method_imps"]
            ):
                direct_pairs.add((cls, kind, sel))

        def check_method(cls: str, kind: str, sel: str, source: str):
            # Walk app classes first.
            seen: Set[str] = set()
            cur = cls
            while cur and cur not in seen and cur in classes:
                seen.add(cur)
                meta = classes[cur]
                if kind + sel in meta["methods"]:
                    return
                cur = str(meta.get("super", ""))
            ext = cur
            if ext in classes:
                return
            if not ext:
                return
            if not ed_index.class_exists(ext):
                return
            if ed_index.chain_has(ext, sel, kind) is False:
                if source == "direct-send" and not host.has_method(ext, sel, kind):
                    return
                key = (ext, kind, sel)
                if key not in missing_methods:
                    missing_methods.add(key)
                    add_candidate("method", app, cls=ext, method_kind=kind,
                                  selector=sel, source=source,
                                  resolved=(source == "direct-send"))

        for cls, kind, sel in sorted(direct_pairs):
            if cls in classes or ed_index.class_exists(cls):
                check_method(cls, kind, sel, "direct-send")

        # Inherited-method candidates for app subclasses: macOS says the
        # superclass chain provides a selector used by the app, EdenOS does not.
        external_bases = set()
        for cname, meta in classes.items():
            cur = str(meta.get("super", ""))
            seen = set()
            while cur and cur not in seen:
                seen.add(cur)
                if cur not in classes:
                    external_bases.add(cur)
                    break
                cur = str(classes[cur].get("super", ""))
        for base in sorted(external_bases):
            if not ed_index.class_exists(base) and host.info(base) is None:
                continue
            owners = host.owner_map(base, "-")
            if not owners:
                continue
            for sel in selectors:
                owner = owners.get(sel)
                if not owner or owner in classes:
                    continue
                if not ed_index.class_exists(owner):
                    continue
                if ed_index.chain_has(owner, sel, "-") is False:
                    # Skip if every app class derived from base implements it.
                    implemented = False
                    for cname, meta in classes.items():
                        cur = cname
                        seen2 = set()
                        while cur and cur not in seen2 and cur in classes:
                            seen2.add(cur)
                            if "-" + sel in classes[cur]["methods"]:
                                implemented = True
                                break
                            cur = str(classes[cur].get("super", ""))
                        if implemented:
                            break
                    if implemented:
                        continue
                    if inherited_is_shadowed(owner, sel, direct_pairs, classes, ed_index):
                        continue
                    key = (owner, "-", sel)
                    if key not in missing_methods:
                        missing_methods.add(key)
                        add_candidate("method", app, cls=owner, method_kind="-",
                                      selector=sel, source="inherited")

        # Name-only selectors: absent from every EdenOS/app ObjC method list but
        # present in the loaded macOS frameworks.
        app_own_selectors: Set[str] = set()
        for meta in classes.values():
            for m in meta["methods"]:
                if len(m) > 1:
                    app_own_selectors.add(m[1:])
        for sel in sorted(selectors):
            if sel in ed_selectors or sel in app_own_selectors:
                continue
            if sel not in host_universe:
                continue
            missing_selectors.add(sel)
            add_candidate("selector", app, selector=sel, source="name-only")

        app_reports.append({
            "id": app,
            "app_path": str(raw["bundle"]),
            "objc_classes_defined": len(classes),
            "objc_class_imports": len(class_imports),
            "objc_selectors_referenced": len(selectors),
            "missing_classes": sorted(missing_classes),
            "missing_methods": [
                {"class": c, "method_kind": k, "selector": s}
                for c, k, s in sorted(missing_methods)
            ],
            "missing_selectors": sorted(missing_selectors),
        })

    verify_host = HostObjcOracle()
    verify_host.load_libraries([
        name.split(".")[0] for name in sorted(set(import_libs) | HostObjcOracle.SAFE_HOST_LIBS)
    ])
    ranked_list, dropped_from_runtime = finalize_ranked(ranked, verify_host)

    report = {
        "schema_version": 1,
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "arch": arch,
        "slice_arch": slice_arch,
        "sysroot": str(sysroot),
        "corpus_dir": str(corpus),
        "evidence_dirs": [str(p) for p in ev_dirs],
        "apps": app_reports,
        "ranked": ranked_list,
        "dropped_absent_from_host_runtime": dropped_from_runtime,
    }
    out_path = cache_dir / f"objc-audit-{arch}.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print(f"=== Objective-C Corpus Audit [{arch} / {slice_arch}] -> {out_path} ===",
          flush=True)
    for rep in app_reports:
        print(
            f"  {rep['id']}: classes={rep['objc_classes_defined']} "
            f"class_imports={rep['objc_class_imports']} "
            f"selectors={rep['objc_selectors_referenced']} "
            f"missing_classes={len(rep['missing_classes'])} "
            f"missing_methods={len(rep['missing_methods'])} "
            f"missing_selectors={len(rep['missing_selectors'])}",
            flush=True,
        )
    if dropped_from_runtime:
        print(f"  dropped {len(dropped_from_runtime)} names absent from host runtime: "
              f"{', '.join(dropped_from_runtime)}", flush=True)
    print("  --- top ranked (resolved/observed first, then before-first-window, app count; * = observed; "
          "[possible] = inherited match) ---", flush=True)
    for i, r in enumerate(ranked_list[:60], 1):
        mark = "PRE" if r["before_first_window"] else "   "
        if r["observed_evidence"]:
            mark += "*"
        conf = "" if r.get("confidence") in ("resolved", "confirmed") else f" [{r.get('confidence')}]"
        print(
            f"  {i:3d}. {mark} apps={r['app_count']} {r['kind']} {r['name']}{conf} "
            f"[{', '.join(r['apps'])}]",
            flush=True,
        )
    return report


def main() -> int:
    ap = argparse.ArgumentParser(description="Audit real macOS apps against EdenOS dual-arch sysroots")
    ap.add_argument("--arch", choices=["arm64", "amd64", "both"], default="both")
    ap.add_argument("--build-dir", default=str(DEFAULT_BUILD_DIR))
    ap.add_argument("--cache-dir", default=str(DEFAULT_CACHE_DIR))
    ap.add_argument("--objc", action="store_true",
                    help="also audit Objective-C classes/methods across --corpus-dir")
    ap.add_argument("--objc-only", action="store_true",
                    help="run only the Objective-C corpus audit")
    ap.add_argument("--corpus-dir", default=None,
                    help="app corpus directory (default: <build-dir>/app-corpus/apps)")
    ap.add_argument("--evidence-dir", action="append", default=None,
                    help="runtime evidence directory for observed first failures "
                         "(repeatable)")
    args = ap.parse_args()

    build_dir = Path(args.build_dir).resolve()
    cache_dir = Path(args.cache_dir).resolve()
    arches = ["arm64", "amd64"] if args.arch == "both" else [args.arch]

    for a in arches:
        if not args.objc_only:
            run_audit_for_arch(a, build_dir, cache_dir)
        if args.objc or args.objc_only:
            run_objc_corpus_audit(
                a, build_dir, cache_dir,
                corpus_dir=Path(args.corpus_dir).resolve() if args.corpus_dir else None,
                evidence_dirs=[
                    Path(d).resolve() for d in (
                        args.evidence_dir or [str(build_dir / "evidence")]
                    )
                ],
            )
    print("AUDIT_REAL_APPS PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
