#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
gen-compdb.py -- Build a unified compile_commands.json for EdenOS static analysis.

Merges existing Ninja CMake compile_commands.json (../build/ninja-{arm64,x86_64}/
compile_commands.json) with synthesized entries matching tools/build/eden-toolchain.mk
for Makefile-built Eden-owned C/C++ sources (CoreServices/, Applications/, Frameworks/,
include/eden/, tools/tests/apitests/, tools/tests/unittests/).

Used by tools/fleet/verify-code.sh so cppcheck runs with `--project=<compdb>` and
exact target defines/include paths (matching LiberNT's compdb workflow).
"""

import argparse
import json
import os
import sys
from pathlib import Path

EDEN_SCAN_DIRS = (
    "CoreServices",
    "Applications",
    "Frameworks",
    "tools/tests/apitests",
    "tools/tests/unittests",
)
C_EXTS = {".c", ".cc", ".cpp", ".cxx"}
SKIP_DIR_NAMES = {
    ".git",
    "build",
    "out",
    "CMakeFiles",
    "__pycache__",
    "gperf",
    "gettext-tiny",
}


def resolve_toolchain(build_dir: Path, arch: str):
    tc = build_dir / "Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    if not (tc / "usr/bin/clang").exists():
        tc = build_dir / "Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    cc = str(tc / "usr/bin/clang") if (tc / "usr/bin/clang").exists() else "/usr/bin/clang"
    cxx = str(tc / "usr/bin/clang++") if (tc / "usr/bin/clang++").exists() else "/usr/bin/clang++"

    if arch == "arm64":
        triple = "aarch64-apple-darwin"
        clang_arch = "arm64"
        sysroot = build_dir / "sysroot-arm64"
        sdks = build_dir / "Developer/Platforms/EdenOS.platform/Developer/SDKs"
        if (sdks / "EdenOS-arm64.sdk/usr/include").is_dir():
            sdkroot = (sdks / "EdenOS-arm64.sdk").resolve()
        else:
            sdkroot = sdks / "ravynOS-arm64.sdk"
        ninja_db = build_dir / "ninja-arm64/compile_commands.json"
        cpu_flags = []
        arch_defs = ["-D__aarch64__=1", "-D__arm64__=1"]
    else:
        triple = "x86_64-apple-darwin"
        clang_arch = "x86_64"
        sysroot = build_dir / "sysroot-amd64"
        sdkroot = build_dir / "Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        ninja_db = build_dir / "ninja-x86_64/compile_commands.json"
        cpu_flags = ["-march=penryn", "-mno-avx", "-mno-avx2", "-mno-fma"]
        arch_defs = ["-D__x86_64__=1"]

    return {
        "cc": cc,
        "cxx": cxx,
        "triple": triple,
        "clang_arch": clang_arch,
        "sysroot": sysroot,
        "sdkroot": sdkroot,
        "ninja_db": ninja_db,
        "cpu_flags": cpu_flags,
        "arch_defs": arch_defs,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Generate unified EdenOS compile_commands.json")
    ap.add_argument("--arch", choices=("arm64", "amd64"), default="arm64")
    ap.add_argument("--out", default=None, help="Output JSON path (default: /tmp/eden-compdb-<arch>.json)")
    args = ap.parse_args()

    repo = Path(__file__).resolve().parents[2]
    build_dir = (repo.parent / "build").resolve()
    out_path = Path(args.out) if args.out else Path(f"/tmp/eden-compdb-{args.arch}.json")

    tc = resolve_toolchain(build_dir, args.arch)
    entries = []
    seen_files = set()

    # 1. Import existing CMake+Ninja compile_commands.json entries first (highest fidelity)
    if tc["ninja_db"].is_file():
        try:
            raw = json.loads(tc["ninja_db"].read_text(encoding="utf-8"))
            for item in raw:
                f = item.get("file")
                if not f:
                    continue
                abs_f = os.path.normpath(os.path.join(item.get("directory", str(repo)), f))
                if os.path.isfile(abs_f) and abs_f not in seen_files:
                    item["file"] = abs_f
                    entries.append(item)
                    seen_files.add(abs_f)
        except Exception as exc:
            print(f"gen-compdb: warning: could not parse {tc['ninja_db']}: {exc}", file=sys.stderr)

    # 2. Synthesize exact eden-toolchain.mk entries for Makefile-built Eden C/C++ files
    common_flags = [
        "-target", tc["triple"],
        "-arch", tc["clang_arch"],
        *tc["cpu_flags"],
        "-mmacosx-version-min=10.15",
        "-D__APPLE__=1",
        "-D__MACH__=1",
        "-D__clang__=1",
        "-D__GNUC__=4",
        *tc["arch_defs"],
        f"-I{repo / 'include'}",
    ]
    if (tc["sdkroot"] / "usr/include").is_dir():
        common_flags.extend(["-isysroot", str(tc["sdkroot"]), f"-isystem{tc['sdkroot'] / 'usr/include'}"])
    if (tc["sysroot"] / "System/Library/Frameworks").is_dir():
        common_flags.append(f"-F{tc['sysroot'] / 'System/Library/Frameworks'}")

    for sub in EDEN_SCAN_DIRS:
        root_sub = repo / sub
        if not root_sub.is_dir():
            continue
        for dirpath, dirnames, filenames in os.walk(root_sub):
            dirnames[:] = [d for d in dirnames if d not in SKIP_DIR_NAMES]
            for fn in filenames:
                ext = os.path.splitext(fn)[1]
                if ext not in C_EXTS:
                    continue
                abs_f = os.path.normpath(os.path.join(dirpath, fn))
                if abs_f in seen_files:
                    continue
                is_cxx = ext in {".cc", ".cpp", ".cxx"}
                compiler = tc["cxx"] if is_cxx else tc["cc"]
                std_flag = "-std=c++17" if is_cxx else "-std=c11"
                local_inc = [f"-I{dirpath}"]
                inc_sub = os.path.join(dirpath, "include")
                if os.path.isdir(inc_sub):
                    local_inc.append(f"-I{inc_sub}")
                cf_dir = str(repo / "Frameworks" / "CoreFoundation")
                if dirpath == cf_dir or dirpath.startswith(cf_dir + os.sep):
                    local_inc.extend(["-DCF_BUILDING_CF=1", "-DDEPLOYMENT_TARGET_MACOSX=1"])
                cmd = [compiler, std_flag, *common_flags, *local_inc, "-c", abs_f]
                entries.append({
                    "directory": str(repo),
                    "arguments": cmd,
                    "file": abs_f,
                })
                seen_files.add(abs_f)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp = out_path.with_suffix(f".json.tmp.{os.getpid()}")
    tmp.write_text(json.dumps(entries, indent=2), encoding="utf-8")
    os.replace(tmp, out_path)
    print(f"gen-compdb [{args.arch}]: wrote {len(entries)} entries -> {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
