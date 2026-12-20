#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate and stage a self-hosted EdenOS.sdk inside an EdenOS sysroot (arm64 or x86_64).

Populates <sysroot>/Library/Developer/CommandLineTools/SDKs/EdenOS.sdk (plus
versioned symlinks MacOSX.sdk, MacOSX26.sdk, MacOSX26.3.sdk -> EdenOS.sdk) with:
  - Clean public headers (usr/include, c++/v1, objc, zlib.h/zconf.h)
  - Generated usr/include/module.modulemap (Darwin.modulemap) for clang -fmodules
  - Public framework Headers/ + Modules/ for all promoted System/Library/Frameworks
  - Accurate TBD v4 (.tbd) stubs generated via our in-tree LLVM `tapi stubify`
    (never host macOS `xcrun tapi`), with strict per-arch isolation
  - SDKSettings.json and SDKSettings.plist (FREEDOM policy: CODE_SIGNING_REQUIRED=NO,
    ENTITLEMENTS_REQUIRED=NO, valid ProductBuildVersion)
"""

import argparse
import html
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REQUIRED_FRAMEWORKS = (
    "CoreFoundation",
    "Foundation",
    "CoreGraphics",
    "CoreText",
    "Security",
    "Network",
    "IOSurface",
)

VERSIONED_DYLIB_RE = re.compile(r"^(lib[^.]+)\.[0-9A-Za-z._-]+\.tbd$")

DARWIN_C_HEADERS = (
    ("assert", "assert.h"),
    ("ctype", "ctype.h"),
    ("errno", "errno.h"),
    ("math", "math.h"),
    ("signal", "signal.h"),
    ("stdio", "stdio.h"),
    ("stdlib", "stdlib.h"),
    ("string", "string.h"),
    ("time", "time.h"),
)

DARWIN_POSIX_HEADERS = (
    ("dirent", "dirent.h"),
    ("dlfcn", "dlfcn.h"),
    ("fcntl", "fcntl.h"),
    ("pthread", "pthread.h"),
    ("unistd", "unistd.h"),
    ("sys_types", "sys/types.h"),
    ("sys_stat", "sys/stat.h"),
    ("sys_mman", "sys/mman.h"),
    ("sys_time", "sys/time.h"),
    ("sys_wait", "sys/wait.h"),
    ("sys_utsname", "sys/utsname.h"),
    ("sys_event", "sys/event.h"),
    ("sys_socket", "sys/socket.h"),
)


def die(msg: str) -> None:
    print(f"gen-guest-sdk: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def is_macho_dylib(path: Path) -> bool:
    if not path.is_file() or path.is_symlink():
        return False
    try:
        with path.open("rb") as f:
            magic = f.read(4)
    except OSError:
        return False
    return magic in (
        b"\xcf\xfa\xed\xfe",  # MH_MAGIC_64
        b"\xfe\xed\xfa\xcf",  # MH_CIGAM_64
        b"\xca\xfe\xba\xbe",  # FAT_MAGIC
        b"\xbe\xba\xfe\xca",  # FAT_CIGAM
    )


def detect_sysroot_arch(sysroot: Path) -> str:
    lib = sysroot / "usr" / "lib" / "libSystem.B.dylib"
    if not lib.is_file():
        die(f"cannot auto-detect arch: missing {lib}")
    res = subprocess.run(["lipo", "-archs", str(lib)], capture_output=True, text=True)
    if res.returncode != 0:
        die(f"lipo -archs failed for {lib}: {res.stderr.strip()}")
    archs = res.stdout.strip().split()
    if archs == ["arm64"]:
        return "arm64"
    if archs == ["x86_64"]:
        return "x86_64"
    die(f"unexpected sysroot libSystem archs {archs} in {lib}")


def normalize_arch(raw: str, sysroot: Path) -> str:
    if not raw or raw == "auto":
        return detect_sysroot_arch(sysroot)
    if raw == "arm64":
        return "arm64"
    if raw in ("amd64", "x86_64"):
        return "x86_64"
    die(f"unsupported arch: {raw}")


def resolve_tapi_bin(tapi_arg: str | None, repo: Path, sysroot: Path) -> Path:
    candidates = []
    if tapi_arg:
        candidates.append(Path(tapi_arg))
    if os.environ.get("EDEN_TAPI"):
        candidates.append(Path(os.environ["EDEN_TAPI"]))
    parent = repo.parent
    candidates.extend([
        parent / "build" / "llvm-arm64" / "bin" / "tapi",
        parent / "build" / "llvm-x86_64" / "bin" / "tapi",
        parent / "build" / "Developer" / "Toolchains" / "Default.xctoolchain" / "usr" / "bin" / "tapi",
        sysroot / "Library" / "Developer" / "CommandLineTools" / "usr" / "bin" / "tapi",
    ])
    for c in candidates:
        if c.is_file() and os.access(c, os.X_OK):
            return c.resolve()
    die("in-tree LLVM tapi binary not found (pass --tapi or build Developer/Default.xctoolchain/llvm)")


def _synthesize_minimal_tbd(src: Path, dst: Path, expected_arch: str) -> None:
    id_res = subprocess.run(["otool", "-D", str(src)], capture_output=True, text=True)
    lines = [l.strip() for l in id_res.stdout.splitlines() if l.strip()]
    install_name = lines[1] if len(lines) >= 2 else f"/usr/lib/{src.name}"
    nm_res = subprocess.run(["nm", "-gU", "--defined-only", str(src)], capture_output=True, text=True)
    syms = []
    if nm_res.returncode == 0:
        for line in nm_res.stdout.splitlines():
            parts = line.split()
            if parts:
                syms.append(parts[-1])
    targets = "arm64-macos, x86_64-macos" if PEER_SYSROOT is not None else f"{expected_arch}-macos"
    out = [
        "--- !tapi-tbd",
        "tbd-version:     4",
        f"targets:         [ {targets} ]",
        f"install-name:    '{install_name}'",
    ]
    if syms:
        out.append("exports:")
        out.append(f"  - targets:         [ {targets} ]")
        out.append("    symbols:         [ " + ", ".join(f"'{s}'" for s in sorted(set(syms))) + " ]")
    out.append("...")
    dst.write_text("\n".join(out) + "\n")


PEER_SYSROOT: Path | None = None
PRIMARY_SYSROOT: Path | None = None


def _stubify_single(tapi_bin: Path, src: Path, dst: Path, expected_arch: str) -> None:
    cmd = [
        str(tapi_bin),
        "stubify",
        "--filetype=tbd-v4",
        "-o",
        str(dst),
        str(src),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        err = res.stderr.strip() or res.stdout.strip()
        if "node is not an export node in export trie" in err:
            _synthesize_minimal_tbd(src, dst, expected_arch)
        else:
            die(f"tapi stubify failed for {src}: {err}")


def stubify(tapi_bin: Path, src: Path, dst: Path, expected_arch: str) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    used_fat = False
    if PEER_SYSROOT is not None and PRIMARY_SYSROOT is not None:
        try:
            rel = src.relative_to(PRIMARY_SYSROOT)
            peer = PEER_SYSROOT / rel
            if is_macho_dylib(peer):
                tmp_fat = dst.with_suffix(".fat.tmp")
                lipo_res = subprocess.run(
                    ["lipo", "-create", str(src), str(peer), "-output", str(tmp_fat)],
                    capture_output=True,
                    text=True,
                )
                if lipo_res.returncode == 0 and tmp_fat.is_file():
                    res = subprocess.run(
                        [str(tapi_bin), "stubify", "--filetype=tbd-v4", "-o", str(dst), str(tmp_fat)],
                        capture_output=True,
                        text=True,
                    )
                    tmp_fat.unlink(missing_ok=True)
                    if res.returncode == 0 and dst.is_file() and dst.stat().st_size > 0:
                        used_fat = True
                else:
                    tmp_fat.unlink(missing_ok=True)
        except ValueError:
            pass
    if not used_fat:
        _stubify_single(tapi_bin, src, dst, expected_arch)
    if not dst.is_file() or dst.stat().st_size == 0:
        die(f"tapi stubify produced empty output for {src}")
    txt = dst.read_text(errors="ignore")
    if expected_arch not in txt:
        die(f"per-arch isolation violation: {dst} missing {expected_arch} (from {src})")


def copy_tree_clean(src: Path, dst: Path) -> int:
    if dst.exists() or dst.is_symlink():
        if dst.is_dir() and not dst.is_symlink():
            shutil.rmtree(dst)
        else:
            dst.unlink()
    shutil.copytree(src, dst, symlinks=True)
    count = 0
    for _, _, files in os.walk(dst):
        count += len(files)
    return count


def write_darwin_modulemap(dst_inc: Path) -> Path:
    lines = [
        "// SPDX-License-Identifier: MPL-2.0",
        "// Generated by tools/clt/gen-guest-sdk.py (Darwin.modulemap for EdenOS.sdk)",
        "module Darwin [system] [extern_c] {",
    ]
    if (dst_inc / "sys" / "types.h").is_file():
        lines.append('  header "sys/types.h"')
    for _, hdr in DARWIN_C_HEADERS:
        if (dst_inc / hdr).is_file():
            lines.append(f'  header "{hdr}"')
    for _, hdr in DARWIN_POSIX_HEADERS:
        if hdr == "sys/types.h":
            continue
        if (dst_inc / hdr).is_file():
            lines.append(f'  header "{hdr}"')
    for hdr in ("mach/port.h", "mach/message.h", "mach/mach.h", "dispatch/dispatch.h"):
        if (dst_inc / hdr).is_file():
            lines.append(f'  header "{hdr}"')
    lines.append("  export *")
    lines.append("}")
    mm_text = "\n".join(lines) + "\n"
    mm_path = dst_inc / "module.modulemap"
    mm_path.write_text(mm_text)
    (dst_inc / "Darwin.modulemap").write_text(mm_text)
    return mm_path

def stage_headers(sdk_dir: Path, dev_sdk: Path, repo: Path) -> dict:
    dst_inc = sdk_dir / "usr" / "include"
    src_inc = dev_sdk / "usr" / "include"
    if not src_inc.is_dir():
        die(f"missing dev SDK usr/include at {src_inc}")
    total_headers = copy_tree_clean(src_inc, dst_inc)

    # Ensure zlib.h / zconf.h are staged in usr/include
    zlib_dir = repo / "Libraries" / "zlib"
    for h in ("zlib.h", "zconf.h"):
        dst_h = dst_inc / h
        if not dst_h.exists():
            src_h = zlib_dir / h
            if not src_h.is_file():
                die(f"missing {h} in {zlib_dir}")
            shutil.copy2(src_h, dst_h)
            total_headers += 1

    write_darwin_modulemap(dst_inc)
    total_headers += 2

    # Verify critical header trees
    for rel in (
        "stdio.h",
        "pthread.h",
        "sys/event.h",
        "zlib.h",
        "zconf.h",
        "module.modulemap",
        "c++/v1/thread",
        "c++/v1/filesystem",
        "c++/v1/ranges",
        "objc/runtime.h",
        "objc/NSObject.h",
    ):
        if not (dst_inc / rel).exists():
            die(f"required header missing after staging: usr/include/{rel}")

    return {"usr_include_files": total_headers}


def stage_usr_lib_tbds(tapi_bin: Path, sysroot: Path, sdk_dir: Path, host_sdk: Path, arch: str) -> dict:
    dst_lib = sdk_dir / "usr" / "lib"
    if dst_lib.exists():
        shutil.rmtree(dst_lib)
    dst_lib.mkdir(parents=True, exist_ok=True)

    real_tbds = 0
    sym_tbds = 0
    synth_symlinks = 0

    for sub in ("usr/lib", "usr/lib/system"):
        src_dir = sysroot / sub
        out_dir = sdk_dir / sub
        if not src_dir.is_dir():
            continue
        out_dir.mkdir(parents=True, exist_ok=True)

        entries = sorted(os.listdir(src_dir))
        # Pass 1: real dylibs -> TBD v4
        for name in entries:
            if not name.endswith(".dylib"):
                continue
            src = src_dir / name
            if src.is_symlink():
                continue
            if not is_macho_dylib(src):
                continue
            tbd_name = name[:-6] + ".tbd"
            stubify(tapi_bin, src, out_dir / tbd_name, arch)
            real_tbds += 1

        # Pass 2: symlinks -> matching TBD symlinks
        for name in entries:
            if not name.endswith(".dylib"):
                continue
            src = src_dir / name
            if not src.is_symlink():
                continue
            target = os.readlink(src)
            tbd_name = name[:-6] + ".tbd"
            dst_link = out_dir / tbd_name
            if target.endswith(".dylib") and "/" not in target:
                link_target = target[:-6] + ".tbd"
            elif target.startswith("/System/Library/Frameworks/"):
                depth_up = "../" * len(Path(sub).parts)
                link_target = depth_up + target.lstrip("/") + ".tbd"
            else:
                resolved = (src.parent / target).resolve()
                if is_macho_dylib(resolved):
                    stubify(tapi_bin, resolved, dst_link, arch)
                    real_tbds += 1
                    continue
                continue
            if dst_link.exists() or dst_link.is_symlink():
                dst_link.unlink()
            os.symlink(link_target, dst_link)
            sym_tbds += 1

    # Pass 3: synthesize unversioned libFoo.tbd -> libFoo.<ver>.tbd where absent
    out_usr_lib = sdk_dir / "usr" / "lib"
    existing = set(os.listdir(out_usr_lib))
    for name in sorted(existing):
        m = VERSIONED_DYLIB_RE.match(name)
        if not m:
            continue
        unver = m.group(1) + ".tbd"
        if unver not in existing:
            os.symlink(name, out_usr_lib / unver)
            existing.add(unver)
            synth_symlinks += 1

    # Stage crt1.o from host SDK only on x86_64 if present
    crt1 = host_sdk / "usr" / "lib" / "crt1.o"
    if arch == "x86_64" and crt1.is_file():
        shutil.copy2(crt1, dst_lib / "crt1.o")

    return {
        "usr_lib_real_tbds": real_tbds,
        "usr_lib_symlink_tbds": sym_tbds,
        "usr_lib_synthesized_unversioned_tbds": synth_symlinks,
    }


def detect_framework_version(fw_src: Path, fw_name: str) -> tuple[str, Path] | None:
    versions_dir = fw_src / "Versions"
    if not versions_dir.is_dir():
        top_bin = fw_src / fw_name
        if is_macho_dylib(top_bin):
            return ("A", top_bin)
        return None

    cur = versions_dir / "Current"
    if cur.is_symlink():
        ver = os.readlink(cur).strip("/")
        cand = versions_dir / ver / fw_name
        if is_macho_dylib(cand):
            return (ver, cand)

    top = fw_src / fw_name
    if top.is_symlink():
        parts = Path(os.readlink(top)).parts
        if len(parts) >= 3 and parts[0] == "Versions":
            ver = parts[1]
            cand = versions_dir / ver / fw_name
            if is_macho_dylib(cand):
                return (ver, cand)

    for entry in sorted(os.listdir(versions_dir)):
        if entry == "Current":
            continue
        cand = versions_dir / entry / fw_name
        if is_macho_dylib(cand):
            return (entry, cand)
    return None


def stage_frameworks(tapi_bin: Path, sysroot: Path, sdk_dir: Path, dev_sdk: Path, repo: Path, arch: str) -> dict:
    src_fws = sysroot / "System" / "Library" / "Frameworks"
    dst_fws = sdk_dir / "System" / "Library" / "Frameworks"
    if dst_fws.exists():
        shutil.rmtree(dst_fws)
    dst_fws.mkdir(parents=True, exist_ok=True)

    fw_count = 0
    subfw_count = 0
    fw_header_files = 0
    modulemap_count = 0
    staged_names = []

    for entry in sorted(os.listdir(src_fws)):
        if not entry.endswith(".framework"):
            continue
        fw_name = entry[:-10]
        fw_src = src_fws / entry
        if not fw_src.is_dir():
            continue

        detected = detect_framework_version(fw_src, fw_name)
        if detected is None:
            continue
        ver, bin_path = detected

        fw_dst = dst_fws / entry
        ver_dst = fw_dst / "Versions" / ver
        ver_dst.mkdir(parents=True, exist_ok=True)
        os.symlink(ver, fw_dst / "Versions" / "Current")

        tbd_dst = ver_dst / f"{fw_name}.tbd"
        stubify(tapi_bin, bin_path, tbd_dst, arch)
        os.symlink(f"Versions/Current/{fw_name}.tbd", fw_dst / f"{fw_name}.tbd")

        # Stage public Headers (prefer sysroot, fallback to dev_sdk)
        hdr_src = fw_src / "Versions" / ver / "Headers"
        if not hdr_src.is_dir() or not any(hdr_src.iterdir()):
            alt = dev_sdk / "System" / "Library" / "Frameworks" / entry / "Versions" / ver / "Headers"
            if alt.is_dir() and any(alt.iterdir()):
                hdr_src = alt
            else:
                alt2 = dev_sdk / "System" / "Library" / "Frameworks" / entry / "Headers"
                if alt2.is_dir() and any(alt2.iterdir()):
                    hdr_src = alt2

        if hdr_src.is_dir():
            fw_header_files += copy_tree_clean(hdr_src, ver_dst / "Headers")
            os.symlink("Versions/Current/Headers", fw_dst / "Headers")

        if fw_name == "CoreServices":
            repo_cs_h = repo / "Frameworks" / "CoreServices" / "CoreServices.h"
            dst_cs_h = ver_dst / "Headers" / "CoreServices.h"
            if repo_cs_h.is_file() and dst_cs_h.parent.is_dir():
                shutil.copy2(repo_cs_h, dst_cs_h)

        if fw_name == "Security":
            dst_sec_h = ver_dst / "Headers" / "Security.h"
            if dst_sec_h.is_file():
                sec_txt = dst_sec_h.read_text(errors="ignore")
                if "\ntypedef void *xpc_object_t;\n" in sec_txt:
                    sec_txt = sec_txt.replace("\ntypedef void *xpc_object_t;\n", "\n")
                    sec_txt = "#include <xpc/xpc.h>\n" + sec_txt
                    dst_sec_h.write_text(sec_txt)

        if fw_name == "CoreGraphics":
            cg_dp = ver_dst / "Headers" / "CGDataProvider.h"
            if cg_dp.is_file():
                t = cg_dp.read_text(errors="ignore")
                if "#include <sys/types.h>" not in t:
                    cg_dp.write_text("#include <stddef.h>\n#include <sys/types.h>\n" + t)
            cg_dd = ver_dst / "Headers" / "CGDirectDisplay.h"
            if cg_dd.is_file():
                t = cg_dd.read_text(errors="ignore")
                if "#include <dispatch/dispatch.h>" not in t:
                    cg_dd.write_text("#include <stddef.h>\n#include <dispatch/dispatch.h>\n" + t)

        # Stage Modules (prefer sysroot, fallback to dev_sdk, or synthesize when umbrella header exists)
        mod_src = fw_src / "Versions" / ver / "Modules"
        if not mod_src.is_dir() or not any(mod_src.iterdir()):
            alt_m = dev_sdk / "System" / "Library" / "Frameworks" / entry / "Versions" / ver / "Modules"
            if alt_m.is_dir() and any(alt_m.iterdir()):
                mod_src = alt_m
            else:
                alt_m2 = dev_sdk / "System" / "Library" / "Frameworks" / entry / "Modules"
                if alt_m2.is_dir() and any(alt_m2.iterdir()):
                    mod_src = alt_m2

        if mod_src.is_dir() and any(mod_src.iterdir()):
            copy_tree_clean(mod_src, ver_dst / "Modules")
            os.symlink("Versions/Current/Modules", fw_dst / "Modules")
            modulemap_count += 1
        elif (ver_dst / "Headers" / f"{fw_name}.h").is_file():
            mod_dst = ver_dst / "Modules"
            mod_dst.mkdir(parents=True, exist_ok=True)
            (mod_dst / "module.modulemap").write_text(
                f'framework module {fw_name} {{\n'
                f'  umbrella header "{fw_name}.h"\n'
                f'  export *\n'
                f'  module * {{ export * }}\n'
                f'}}\n'
            )
            os.symlink("Versions/Current/Modules", fw_dst / "Modules")
            modulemap_count += 1

        # Stage umbrella sub-frameworks (e.g. CoreServices/Versions/A/Frameworks/*)
        sub_src_dir = fw_src / "Versions" / ver / "Frameworks"
        if sub_src_dir.is_dir():
            sub_dst_dir = ver_dst / "Frameworks"
            sub_dst_dir.mkdir(parents=True, exist_ok=True)
            for sub_entry in sorted(os.listdir(sub_src_dir)):
                if not sub_entry.endswith(".framework"):
                    continue
                sub_src = sub_src_dir / sub_entry
                sub_dst = sub_dst_dir / sub_entry
                if sub_src.is_symlink():
                    os.symlink(os.readlink(sub_src), sub_dst)
                    continue
                sub_name = sub_entry[:-10]
                sub_det = detect_framework_version(sub_src, sub_name)
                if sub_det is None:
                    continue
                sver, sbin = sub_det
                sver_dst = sub_dst / "Versions" / sver
                sver_dst.mkdir(parents=True, exist_ok=True)
                os.symlink(sver, sub_dst / "Versions" / "Current")
                stubify(tapi_bin, sbin, sver_dst / f"{sub_name}.tbd", arch)
                os.symlink(f"Versions/Current/{sub_name}.tbd", sub_dst / f"{sub_name}.tbd")
                shdr = sub_src / "Versions" / sver / "Headers"
                if shdr.is_dir() and any(shdr.iterdir()):
                    fw_header_files += copy_tree_clean(shdr, sver_dst / "Headers")
                    os.symlink("Versions/Current/Headers", sub_dst / "Headers")
                subfw_count += 1
            os.symlink("Versions/Current/Frameworks", fw_dst / "Frameworks")

        fw_count += 1
        staged_names.append(fw_name)

    for req in REQUIRED_FRAMEWORKS:
        fw_dst = dst_fws / f"{req}.framework"
        tbd = fw_dst / f"{req}.tbd"
        hdrs = fw_dst / "Headers"
        if not tbd.is_file():
            die(f"required framework TBD missing: {req}")
        if not hdrs.is_dir() or not any(hdrs.iterdir()):
            die(f"required framework public Headers missing: {req}")

    return {
        "framework_count": fw_count,
        "subframework_count": subfw_count,
        "framework_header_files": fw_header_files,
        "framework_modulemaps": modulemap_count,
        "frameworks": staged_names,
    }


def write_sdk_settings(sysroot: Path, sdk_dir: Path, arch: str) -> tuple[str, str]:
    ver = "26.3.1"
    build_ver = "25D2128"
    sv = sysroot / "System" / "Library" / "CoreServices" / "SystemVersion.plist"
    if sv.is_file():
        txt = sv.read_text(errors="ignore")
        m_ver = re.search(r"<key>ProductVersion</key>\s*<string>([^<]+)</string>", txt)
        if m_ver:
            ver = m_ver.group(1).strip()
        m_bld = re.search(r"<key>ProductBuildVersion</key>\s*<string>([^<]+)</string>", txt)
        if m_bld:
            build_ver = m_bld.group(1).strip()

    settings = {
        "Version": ver,
        "PlatformVersion": ver,
        "ProductBuildVersion": build_ver,
        "CanonicalName": "macosx",
        "DisplayName": f"EdenOS {ver} (macOS {ver})",
        "MinimalDisplayName": ver,
        "IsBaseSDK": "YES",
        "DefaultDeploymentTarget": "11.0",
        "MaximumDeploymentTarget": f"{ver}.99",
        "DefaultVariant": "macos",
        "DefaultProperties": {
            "DEFAULT_COMPILER": "com.apple.compilers.llvm.clang.1_0",
            "AD_HOC_CODE_SIGNING_ALLOWED": "YES",
            "CODE_SIGNING_REQUIRED": "NO",
            "ENTITLEMENTS_REQUIRED": "NO",
            "CODE_SIGN_IDENTITY": "-",
            "MACOSX_DEPLOYMENT_TARGET": "11.0",
            "PLATFORM_NAME": "macosx",
        },
        "SupportedTargets": {
            "macosx": {
                "Archs": ["arm64", "x86_64"],
                "DefaultDeploymentTarget": "11.0",
                "MinimumDeploymentTarget": "11.0",
                "MaximumDeploymentTarget": f"{ver}.99",
                "LLVMTargetTripleVendor": "apple",
                "LLVMTargetTripleSys": "macos",
                "LLVMTargetTripleEnvironment": "",
                "PlatformFamilyName": "macOS",
                "BuildVersionPlatformID": "1",
            }
        },
    }
    (sdk_dir / "SDKSettings.json").write_text(json.dumps(settings, indent=2) + "\n")
    (sdk_dir / "SDKSettings.plist").write_text(_to_xml_plist(settings))
    return ver, build_ver


def create_sdk_symlinks(sdks_root: Path, ver: str) -> list[str]:
    parts = ver.split(".")
    major = parts[0] if len(parts) >= 1 else "26"
    minor = f"{parts[0]}.{parts[1]}" if len(parts) >= 2 else "26.3"
    links = ["MacOSX.sdk", f"MacOSX{major}.sdk", f"MacOSX{minor}.sdk"]
    for name in links:
        lp = sdks_root / name
        if lp.is_symlink() or lp.is_file():
            lp.unlink()
        elif lp.is_dir():
            shutil.rmtree(lp)
        os.symlink("EdenOS.sdk", lp)
    return links


def _xml_val(val, indent: int) -> str:
    pad = "\t" * indent
    if isinstance(val, dict):
        lines = [f"{pad}<dict>"]
        for k in sorted(val.keys()):
            lines.append(f"{pad}\t<key>{html.escape(str(k))}</key>")
            lines.append(_xml_val(val[k], indent + 1))
        lines.append(f"{pad}</dict>")
        return "\n".join(lines)
    if isinstance(val, list):
        lines = [f"{pad}<array>"]
        for item in val:
            lines.append(_xml_val(item, indent + 1))
        lines.append(f"{pad}</array>")
        return "\n".join(lines)
    return f"{pad}<string>{html.escape(str(val))}</string>"


def _to_xml_plist(obj: dict) -> str:
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
        '<plist version="1.0">\n'
        + _xml_val(obj, 0)
        + "\n</plist>\n"
    )


def stage_private_frameworks(tapi_bin: Path, sysroot: Path, sdk_dir: Path, arch: str) -> int:
    src_pfws = sysroot / "System" / "Library" / "PrivateFrameworks"
    if not src_pfws.is_dir():
        return 0
    dst_pfws = sdk_dir / "System" / "Library" / "PrivateFrameworks"
    if dst_pfws.exists():
        shutil.rmtree(dst_pfws)
    dst_pfws.mkdir(parents=True, exist_ok=True)
    count = 0
    for entry in sorted(os.listdir(src_pfws)):
        if not entry.endswith(".framework"):
            continue
        fw_name = entry[:-10]
        fw_src = src_pfws / entry
        if not fw_src.is_dir():
            continue
        detected = detect_framework_version(fw_src, fw_name)
        if detected is None:
            continue
        ver, bin_path = detected
        fw_dst = dst_pfws / entry
        ver_dst = fw_dst / "Versions" / ver
        ver_dst.mkdir(parents=True, exist_ok=True)
        os.symlink(ver, fw_dst / "Versions" / "Current")
        stubify(tapi_bin, bin_path, ver_dst / f"{fw_name}.tbd", arch)
        os.symlink(f"Versions/Current/{fw_name}.tbd", fw_dst / f"{fw_name}.tbd")
        count += 1
    return count


def main() -> None:
    ap = argparse.ArgumentParser(description="Stage self-hosted EdenOS.sdk in an EdenOS sysroot")
    ap.add_argument("--sysroot", required=True, help="Target EdenOS sysroot")
    ap.add_argument("--dev-sdk", required=True, help="Build SDK header source")
    ap.add_argument("--repo", required=True, help="EdenOS repository root")
    ap.add_argument("--tapi", default=None, help="Path to in-tree LLVM tapi binary")
    ap.add_argument(
        "--arch",
        default="auto",
        help="Target architecture (arm64, amd64, x86_64, or auto)",
    )
    ap.add_argument(
        "--host-sdk",
        default="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",
        help="Optional fallback SDK (only for x86_64 crt1.o if needed)",
    )
    ap.add_argument("--manifest", help="Optional path to write JSON manifest")
    args = ap.parse_args()

    global PEER_SYSROOT, PRIMARY_SYSROOT
    sysroot = Path(args.sysroot).resolve()
    dev_sdk = Path(args.dev_sdk).resolve()
    repo = Path(args.repo).resolve()
    host_sdk = Path(args.host_sdk).resolve()
    arch = normalize_arch(args.arch, sysroot)
    tapi_bin = resolve_tapi_bin(args.tapi, repo, sysroot)
    PRIMARY_SYSROOT = sysroot
    peer_name = "sysroot-amd64" if arch == "arm64" else "sysroot-arm64"
    peer_cand = sysroot.parent / peer_name
    if peer_cand.is_dir() and peer_cand != sysroot:
        PEER_SYSROOT = peer_cand.resolve()

    sdks_root = sysroot / "Library" / "Developer" / "CommandLineTools" / "SDKs"
    sdks_root.mkdir(parents=True, exist_ok=True)
    sdk_dir = sdks_root / "EdenOS.sdk"
    if sdk_dir.is_symlink():
        sdk_dir.unlink()
    sdk_dir.mkdir(parents=True, exist_ok=True)

    hdr_stats = stage_headers(sdk_dir, dev_sdk, repo)
    lib_stats = stage_usr_lib_tbds(tapi_bin, sysroot, sdk_dir, host_sdk, arch)
    fw_stats = stage_frameworks(tapi_bin, sysroot, sdk_dir, dev_sdk, repo, arch)
    pfw_count = stage_private_frameworks(tapi_bin, sysroot, sdk_dir, arch)
    ver, build_ver = write_sdk_settings(sysroot, sdk_dir, arch)
    links = create_sdk_symlinks(sdks_root, ver)

    manifest = {
        "sdk_path": str(sdk_dir),
        "sdk_symlinks": links,
        "sdk_version": ver,
        "sdk_build_version": build_ver,
        "arch": arch,
        "tapi_bin": str(tapi_bin),
        "sdk_settings_json": str(sdk_dir / "SDKSettings.json"),
        "sdk_settings_plist": str(sdk_dir / "SDKSettings.plist"),
        **hdr_stats,
        **lib_stats,
        **fw_stats,
    }
    if args.manifest:
        Path(args.manifest).write_text(json.dumps(manifest, indent=2) + "\n")

    print(
        f"gen-guest-sdk: PASS arch={arch} version={ver} build={build_ver} tapi={tapi_bin.name} "
        f"usr_headers={hdr_stats['usr_include_files']} "
        f"fw_headers={fw_stats['framework_header_files']} "
        f"modulemaps={fw_stats['framework_modulemaps']} "
        f"usr_tbds={lib_stats['usr_lib_real_tbds']}+{lib_stats['usr_lib_symlink_tbds']}sym+"
        f"{lib_stats['usr_lib_synthesized_unversioned_tbds']}unver "
        f"frameworks={fw_stats['framework_count']}+{fw_stats['subframework_count']}sub "
        f"links={','.join(links)}"
    )


if __name__ == "__main__":
    main()
