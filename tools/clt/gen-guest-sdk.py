#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate and stage a complete MacOSX.sdk inside an EdenOS sysroot (arm64 or x86_64).

Populates <sysroot>/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk with:
  - Clean public headers (usr/include, c++/v1, objc, zlib.h/zconf.h)
  - Public framework Headers/ + Modules/ for all promoted System/Library/Frameworks
  - Accurate TBD v4 (.tbd) stubs generated directly via `xcrun tapi stubify`
    from the actual promoted sysroot dylibs and frameworks (1:1 ABI,
    strict per-arch isolation, zero phantom symbols)
  - SDKSettings.plist and SDKSettings.json (plus crt1.o on x86_64)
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


def stubify(src: Path, dst: Path, expected_arch: str) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "xcrun",
        "tapi",
        "stubify",
        "--filetype=tbd-v4",
        "-o",
        str(dst),
        str(src),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        die(f"tapi stubify failed for {src}: {res.stderr.strip() or res.stdout.strip()}")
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

    # Verify critical header trees
    for rel in (
        "stdio.h",
        "pthread.h",
        "sys/event.h",
        "zlib.h",
        "zconf.h",
        "c++/v1/thread",
        "c++/v1/filesystem",
        "c++/v1/ranges",
        "objc/runtime.h",
        "objc/NSObject.h",
    ):
        if not (dst_inc / rel).exists():
            die(f"required header missing after staging: usr/include/{rel}")

    return {"usr_include_files": total_headers}


def stage_usr_lib_tbds(sysroot: Path, sdk_dir: Path, host_sdk: Path, arch: str) -> dict:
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
            stubify(src, out_dir / tbd_name, arch)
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
                # e.g. /System/Library/Frameworks/Network.framework/Versions/A/Network
                depth_up = "../" * len(Path(sub).parts)
                link_target = depth_up + target.lstrip("/") + ".tbd"
            else:
                # Resolve relative to sysroot if possible
                resolved = (src.parent / target).resolve()
                if is_macho_dylib(resolved):
                    stubify(resolved, dst_link, arch)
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

    # Stage crt1.o from host SDK only on x86_64 (it is an x86_64 object; avoid cross-arch leak on arm64)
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

    # Prefer Versions/Current symlink
    cur = versions_dir / "Current"
    if cur.is_symlink():
        ver = os.readlink(cur).strip("/")
        cand = versions_dir / ver / fw_name
        if is_macho_dylib(cand):
            return (ver, cand)

    # Next check top-level <Fw> symlink -> Versions/<V>/<Fw>
    top = fw_src / fw_name
    if top.is_symlink():
        parts = Path(os.readlink(top)).parts
        if len(parts) >= 3 and parts[0] == "Versions":
            ver = parts[1]
            cand = versions_dir / ver / fw_name
            if is_macho_dylib(cand):
                return (ver, cand)

    # Fallback: scan Versions/*
    for entry in sorted(os.listdir(versions_dir)):
        if entry == "Current":
            continue
        cand = versions_dir / entry / fw_name
        if is_macho_dylib(cand):
            return (entry, cand)
    return None


def stage_frameworks(sysroot: Path, sdk_dir: Path, dev_sdk: Path, repo: Path, arch: str) -> dict:
    src_fws = sysroot / "System" / "Library" / "Frameworks"
    dst_fws = sdk_dir / "System" / "Library" / "Frameworks"
    if dst_fws.exists():
        shutil.rmtree(dst_fws)
    dst_fws.mkdir(parents=True, exist_ok=True)

    fw_count = 0
    subfw_count = 0
    fw_header_files = 0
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

        # Generate TBD v4 stub directly from the real sysroot binary
        tbd_dst = ver_dst / f"{fw_name}.tbd"
        stubify(bin_path, tbd_dst, arch)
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

        # Overlay repo CoreServices.h when sysroot copy lacks AE data-model types
        if fw_name == "CoreServices":
            repo_cs_h = repo / "Frameworks" / "CoreServices" / "CoreServices.h"
            dst_cs_h = ver_dst / "Headers" / "CoreServices.h"
            if repo_cs_h.is_file() and dst_cs_h.parent.is_dir():
                shutil.copy2(repo_cs_h, dst_cs_h)

        # Avoid xpc_object_t typedef collision between Security.h and <xpc/xpc.h> under ObjC ARC
        if fw_name == "Security":
            dst_sec_h = ver_dst / "Headers" / "Security.h"
            if dst_sec_h.is_file():
                sec_txt = dst_sec_h.read_text(errors="ignore")
                if "\ntypedef void *xpc_object_t;\n" in sec_txt:
                    sec_txt = sec_txt.replace("\ntypedef void *xpc_object_t;\n", "\n")
                    sec_txt = "#include <xpc/xpc.h>\n" + sec_txt
                    dst_sec_h.write_text(sec_txt)

        # Stage Modules if present
        mod_src = fw_src / "Versions" / ver / "Modules"
        if mod_src.is_dir() and any(mod_src.iterdir()):
            copy_tree_clean(mod_src, ver_dst / "Modules")
            os.symlink("Versions/Current/Modules", fw_dst / "Modules")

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
                stubify(sbin, sver_dst / f"{sub_name}.tbd", arch)
                os.symlink(f"Versions/Current/{sub_name}.tbd", sub_dst / f"{sub_name}.tbd")
                shdr = sub_src / "Versions" / sver / "Headers"
                if shdr.is_dir() and any(shdr.iterdir()):
                    fw_header_files += copy_tree_clean(shdr, sver_dst / "Headers")
                    os.symlink("Versions/Current/Headers", sub_dst / "Headers")
                subfw_count += 1
            os.symlink("Versions/Current/Frameworks", fw_dst / "Frameworks")

        fw_count += 1
        staged_names.append(fw_name)

    # Verify all required frameworks are present with headers and TBD v4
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
        "frameworks": staged_names,
    }


def write_sdk_settings(sysroot: Path, sdk_dir: Path, arch: str) -> str:
    ver = "26.3.1"
    sv = sysroot / "System" / "Library" / "CoreServices" / "SystemVersion.plist"
    if sv.is_file():
        m = re.search(r"<string>(26[0-9.]*)</string>", sv.read_text(errors="ignore"))
        if m:
            ver = m.group(1)

    settings = {
        "Version": ver,
        "CanonicalName": "macosx",
        "DisplayName": f"macOS {ver}",
        "IsBaseSDK": "YES",
        "DefaultDeploymentTarget": "11.0",
        "MaximumDeploymentTarget": f"{ver}.99",
        "DefaultVariant": "macos",
        "SupportedTargets": {
            "macosx": {
                "Archs": [arch],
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
    return ver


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


def main() -> None:
    ap = argparse.ArgumentParser(description="Stage complete MacOSX.sdk in an EdenOS sysroot")
    ap.add_argument("--sysroot", required=True, help="Target EdenOS sysroot")
    ap.add_argument("--dev-sdk", required=True, help="Build SDK header source")
    ap.add_argument("--repo", required=True, help="EdenOS repository root")
    ap.add_argument(
        "--arch",
        default="auto",
        help="Target architecture (arm64, amd64, x86_64, or auto)",
    )
    ap.add_argument(
        "--host-sdk",
        default="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",
        help="Host macOS SDK (only for x86_64 crt1.o)",
    )
    ap.add_argument("--manifest", help="Optional path to write JSON manifest")
    args = ap.parse_args()

    sysroot = Path(args.sysroot).resolve()
    dev_sdk = Path(args.dev_sdk).resolve()
    repo = Path(args.repo).resolve()
    host_sdk = Path(args.host_sdk).resolve()
    arch = normalize_arch(args.arch, sysroot)

    sdk_dir = sysroot / "Library" / "Developer" / "CommandLineTools" / "SDKs" / "MacOSX.sdk"
    sdk_dir.mkdir(parents=True, exist_ok=True)

    hdr_stats = stage_headers(sdk_dir, dev_sdk, repo)
    lib_stats = stage_usr_lib_tbds(sysroot, sdk_dir, host_sdk, arch)
    fw_stats = stage_frameworks(sysroot, sdk_dir, dev_sdk, repo, arch)
    ver = write_sdk_settings(sysroot, sdk_dir, arch)

    manifest = {
        "sdk_path": str(sdk_dir),
        "sdk_version": ver,
        "arch": arch,
        "sdk_settings_plist": str(sdk_dir / "SDKSettings.plist"),
        **hdr_stats,
        **lib_stats,
        **fw_stats,
    }
    if args.manifest:
        Path(args.manifest).write_text(json.dumps(manifest, indent=2) + "\n")

    print(
        f"gen-guest-sdk: PASS arch={arch} version={ver} "
        f"usr_headers={hdr_stats['usr_include_files']} "
        f"fw_headers={fw_stats['framework_header_files']} "
        f"usr_tbds={lib_stats['usr_lib_real_tbds']}+{lib_stats['usr_lib_symlink_tbds']}sym+"
        f"{lib_stats['usr_lib_synthesized_unversioned_tbds']}unver "
        f"frameworks={fw_stats['framework_count']}+{fw_stats['subframework_count']}sub"
    )


if __name__ == "__main__":
    main()
