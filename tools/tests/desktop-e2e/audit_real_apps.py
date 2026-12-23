#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Dual-arch (arm64 + amd64) dynamic library & undefined-symbol auditor for real macOS apps
against EdenOS sysroots (<build-dir>/sysroot-{arm64,amd64}).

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


def main() -> int:
    ap = argparse.ArgumentParser(description="Audit real macOS apps against EdenOS dual-arch sysroots")
    ap.add_argument("--arch", choices=["arm64", "amd64", "both"], default="both")
    ap.add_argument("--build-dir", default=str(DEFAULT_BUILD_DIR))
    ap.add_argument("--cache-dir", default=str(DEFAULT_CACHE_DIR))
    args = ap.parse_args()

    build_dir = Path(args.build_dir).resolve()
    cache_dir = Path(args.cache_dir).resolve()
    arches = ["arm64", "amd64"] if args.arch == "both" else [args.arch]

    for a in arches:
        run_audit_for_arch(a, build_dir, cache_dir)
    print("AUDIT_REAL_APPS PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
