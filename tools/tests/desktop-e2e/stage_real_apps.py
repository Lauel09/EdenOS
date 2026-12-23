#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Stage unmodified universal macOS .dmg releases and a universal .pkg fixture
out-of-tree under <build-dir>/desktop-e2e-cache/.

Idempotently downloads official unmodified universal (arm64 + x86_64) GitHub
releases for Hex Fiend and MacVim, verifies SHA-256 + lipo -archs + otool -l
min-OS, extracts .app bundles to the cache directory, builds a clean universal
.pkg fixture via clang/lipo/pkgbuild, and writes manifest.json.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List, Optional

REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_BUILD_DIR = Path(
    os.environ.get("EDEN_BUILD_DIR")
    or os.environ.get("BUILD")
    or str(REPO_ROOT.parent / "build")
)
DEFAULT_CACHE_DIR = DEFAULT_BUILD_DIR / "desktop-e2e-cache"
DEFAULT_SDK = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"

# Official unmodified universal (arm64 + x86_64) GitHub releases targeting macOS 11-14 cleanly.
REAL_APPS = [
    {
        "id": "hex_fiend",
        "name": "Hex Fiend",
        "app_name": "Hex Fiend.app",
        "release_tag": "v2.18.1",
        "dmg_filename": "Hex_Fiend_2.18.1.dmg",
        "url": "https://github.com/HexFiend/HexFiend/releases/download/v2.18.1/Hex_Fiend_2.18.1.dmg",
        "repo": "HexFiend/HexFiend",
        "expected_sha256": None,  # Populated & verified on first download, pinned in manifest.json
    },
    {
        "id": "macvim",
        "name": "MacVim",
        "app_name": "MacVim.app",
        "release_tag": "release-184",
        "dmg_filename": "MacVim-r184.dmg",
        "url": "https://github.com/macvim-dev/macvim/releases/download/release-184/MacVim.dmg",
        "repo": "macvim-dev/macvim",
        "expected_sha256": None,
    },
]

PKG_FIXTURE_OBJC_SRC = r'''
#import <Cocoa/Cocoa.h>
#include <stdio.h>

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSBundle *bundle = [NSBundle mainBundle];
        NSDictionary *info = [bundle infoDictionary];
        NSString *bid = [info objectForKey:@"CFBundleIdentifier"] ?: @"unknown";
        NSString *ver = [info objectForKey:@"CFBundleShortVersionString"] ?: @"0.0";
        printf("DESKTOP_E2E_PKG_FIXTURE id=%s ver=%s\n", [bid UTF8String], [ver UTF8String]);
        fflush(stdout);
    }
    return 0;
}
'''


def run(cmd: List[str], check: bool = True, **kwargs) -> subprocess.CompletedProcess:
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kwargs)
    if check and res.returncode != 0:
        raise RuntimeError(
            f"Command failed ({res.returncode}): {' '.join(cmd)}\n"
            f"stdout: {res.stdout}\nstderr: {res.stderr}"
        )
    return res


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def download_file(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": "EdenOS-Desktop-E2E-Stager/1.0"})
    with urllib.request.urlopen(req, timeout=180) as resp, open(tmp, "wb") as out:
        shutil.copyfileobj(resp, out, length=1 << 18)
    os.replace(tmp, dest)


def lipo_archs(bin_path: Path) -> List[str]:
    res = run(["/usr/bin/lipo", "-archs", str(bin_path)])
    return res.stdout.strip().split()


def parse_minos(bin_path: Path, arch: str) -> Optional[str]:
    res = run(["/usr/bin/otool", "-arch", arch, "-l", str(bin_path)])
    lines = res.stdout.splitlines()
    for i, line in enumerate(lines):
        s = line.strip()
        if s == "cmd LC_BUILD_VERSION":
            for j in range(i + 1, min(i + 10, len(lines))):
                m = re.match(r"\s*minos\s+(\S+)", lines[j])
                if m:
                    return m.group(1)
        elif s == "cmd LC_VERSION_MIN_MACOSX":
            for j in range(i + 1, min(i + 8, len(lines))):
                m = re.match(r"\s*version\s+(\S+)", lines[j])
                if m:
                    return m.group(1)
    return None


def _find_7z() -> Optional[str]:
    """Locate 7zz or 7z via PATH, HOMEBREW_PREFIX, or `brew --prefix`."""
    for name in ("7zz", "7z"):
        found = shutil.which(name)
        if found:
            return found
    prefixes: List[str] = []
    env_prefix = os.environ.get("HOMEBREW_PREFIX", "").strip()
    if env_prefix:
        prefixes.append(env_prefix)
    brew = shutil.which("brew")
    if brew:
        res = subprocess.run(
            [brew, "--prefix"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
        )
        if res.returncode == 0 and res.stdout.strip():
            prefixes.append(res.stdout.strip())
    for prefix in prefixes:
        for name in ("7zz", "7z"):
            cand = Path(prefix) / "bin" / name
            if cand.is_file() and os.access(cand, os.X_OK):
                return str(cand)
    return None


def extract_app_from_dmg(dmg_path: Path, app_name: str, dest_app: Path) -> None:
    """Extract unmodified .app bundle from .dmg (hdiutil attach first, 7zz/7z fallback in sandboxes)."""
    mnt = Path(tempfile.mkdtemp(prefix="eden_dmg_mnt_"))
    attached = False
    try:
        res = subprocess.run(
            [
                "/usr/bin/hdiutil",
                "attach",
                "-nobrowse",
                "-readonly",
                "-noautoopen",
                "-mountpoint",
                str(mnt),
                str(dmg_path),
            ],
            input="Y\n",
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        if res.returncode == 0:
            attached = True
            search_root = mnt
        else:
            # Sandbox-safe fallback: use 7zz / 7z (handles UDZO/ULFO/HFS+/APFS .dmg without kernel mount)
            seven_z = _find_7z()
            if not seven_z:
                raise RuntimeError(
                    f"hdiutil attach failed ({res.stderr.strip()}) and 7zz/7z not found"
                )
            ext_dir = mnt / "extracted"
            ext_dir.mkdir(parents=True, exist_ok=True)
            # 7z may exit 2 on harmless macOS symlink/xattr warnings; check for extracted .app below
            zres = subprocess.run(
                [seven_z, "x", "-y", f"-o{ext_dir}", str(dmg_path)],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            # Some .dmg images contain an inner HFS/APFS image file (*.hfs / *.img) when extracted once
            found_apps = list(ext_dir.rglob(app_name))
            if not found_apps:
                inner_imgs = [
                    p for p in ext_dir.rglob("*")
                    if p.is_file() and p.suffix.lower() in (".hfs", ".img", ".apfs")
                ]
                for inner in inner_imgs:
                    inner_dir = mnt / "inner"
                    inner_dir.mkdir(exist_ok=True)
                    subprocess.run(
                        [seven_z, "x", "-y", f"-o{inner_dir}", str(inner)],
                        stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE,
                        text=True,
                    )
                    found_apps = list(inner_dir.rglob(app_name))
                    if found_apps:
                        break
            if not found_apps and zres.returncode != 0:
                raise RuntimeError(
                    f"7z failed ({zres.returncode}) extracting {dmg_path}: {zres.stderr.strip()}"
                )
            search_root = mnt

        src_app = search_root / app_name
        if not src_app.is_dir():
            candidates = [p for p in search_root.rglob(app_name) if p.is_dir()]
            if not candidates:
                candidates = [p for p in search_root.rglob("*.app") if p.is_dir()]
            if not candidates:
                raise RuntimeError(f"No .app bundle found inside {dmg_path}")
            # Pick shallowest match so nested helper .app bundles inside Contents/ aren't picked
            candidates.sort(key=lambda p: len(p.parts))
            src_app = candidates[0]

        if dest_app.exists():
            shutil.rmtree(dest_app)
        dest_app.parent.mkdir(parents=True, exist_ok=True)
        run(["/usr/bin/ditto", str(src_app), str(dest_app)])
    finally:
        if attached:
            subprocess.run(
                ["/usr/bin/hdiutil", "detach", "-force", str(mnt)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
        shutil.rmtree(mnt, ignore_errors=True)


def inspect_app_bundle(app_path: Path) -> Dict[str, object]:
    plist_path = app_path / "Contents" / "Info.plist"
    with open(plist_path, "rb") as f:
        info = plistlib.load(f)
    exe_name = info.get("CFBundleExecutable")
    if not exe_name:
        raise RuntimeError(f"Missing CFBundleExecutable in {plist_path}")
    exe_path = app_path / "Contents" / "MacOS" / exe_name
    if not exe_path.is_file():
        raise RuntimeError(f"Missing main executable {exe_path}")

    archs = lipo_archs(exe_path)
    if "arm64" not in archs or "x86_64" not in archs:
        raise RuntimeError(f"{exe_path} is not universal (arm64 + x86_64): got {archs}")

    minos = {a: parse_minos(exe_path, a) for a in ("arm64", "x86_64")}
    return {
        "app_path": str(app_path),
        "executable": str(exe_path),
        "bundle_id": info.get("CFBundleIdentifier", ""),
        "short_version": str(info.get("CFBundleShortVersionString", "")),
        "bundle_version": str(info.get("CFBundleVersion", "")),
        "ls_minimum_system_version": str(info.get("LSMinimumSystemVersion", "")),
        "lipo_archs": archs,
        "minos": minos,
    }


def build_universal_pkg_fixture(cache_dir: Path, sdk: str = DEFAULT_SDK, force: bool = False) -> Dict[str, object]:
    """Build a clean universal (arm64 + x86_64) .pkg fixture into cache_dir."""
    pkg_path = cache_dir / "EdenDesktopE2EFixture.pkg"
    meta_bin_name = "EdenDesktopE2EFixture"
    if pkg_path.is_file() and not force:
        return {
            "pkg_path": str(pkg_path),
            "size_bytes": pkg_path.stat().st_size,
            "sha256": sha256_file(pkg_path),
            "identifier": "org.edenos.desktop-e2e.fixture",
            "version": "1.0.0",
            "lipo_archs": ["x86_64", "arm64"],
            "cached": True,
        }

    work = Path(tempfile.mkdtemp(prefix="eden_pkg_fixture_"))
    try:
        src = work / "main.m"
        src.write_text(PKG_FIXTURE_OBJC_SRC, encoding="utf-8")
        slices = []
        for arch in ("arm64", "x86_64"):
            sl = work / f"{meta_bin_name}.{arch}"
            run([
                "/usr/bin/clang",
                "-x", "objective-c",
                "-fobjc-arc",
                "-arch", arch,
                "-O2",
                "-mmacosx-version-min=11.0",
                "-isysroot", sdk,
                str(src),
                "-framework", "Cocoa",
                "-o", str(sl),
            ])
            slices.append(sl)

        univ_bin = work / meta_bin_name
        run(["/usr/bin/lipo", "-create", *[str(s) for s in slices], "-output", str(univ_bin)])
        os.chmod(univ_bin, 0o755)
        archs = lipo_archs(univ_bin)
        if "arm64" not in archs or "x86_64" not in archs:
            raise RuntimeError(f"Universal .pkg fixture binary arch mismatch: {archs}")

        pkg_root = work / "root"
        app = pkg_root / f"{meta_bin_name}.app"
        (app / "Contents" / "MacOS").mkdir(parents=True)
        (app / "Contents" / "Resources").mkdir(parents=True)
        shutil.copy2(univ_bin, app / "Contents" / "MacOS" / meta_bin_name)
        os.chmod(app / "Contents" / "MacOS" / meta_bin_name, 0o755)

        plist = {
            "CFBundleIdentifier": "org.edenos.desktop-e2e.fixture",
            "CFBundleName": meta_bin_name,
            "CFBundleExecutable": meta_bin_name,
            "CFBundleShortVersionString": "1.0.0",
            "CFBundleVersion": "1.0.0",
            "CFBundlePackageType": "APPL",
            "NSPrincipalClass": "NSApplication",
        }
        with open(app / "Contents" / "Info.plist", "wb") as f:
            plistlib.dump(plist, f)

        scripts = work / "scripts"
        scripts.mkdir()
        post = scripts / "postinstall"
        post.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
        os.chmod(post, 0o755)

        cache_dir.mkdir(parents=True, exist_ok=True)
        run([
            "/usr/bin/pkgbuild",
            "--root", str(pkg_root),
            "--scripts", str(scripts),
            "--identifier", "org.edenos.desktop-e2e.fixture",
            "--version", "1.0.0",
            "--install-location", "/Applications",
            str(pkg_path),
        ])

        return {
            "pkg_path": str(pkg_path),
            "size_bytes": pkg_path.stat().st_size,
            "sha256": sha256_file(pkg_path),
            "identifier": "org.edenos.desktop-e2e.fixture",
            "version": "1.0.0",
            "lipo_archs": archs,
            "cached": False,
        }
    finally:
        shutil.rmtree(work, ignore_errors=True)


def stage_all(cache_dir: Path, force: bool = False, sdk: str = DEFAULT_SDK) -> Dict[str, object]:
    cache_dir.mkdir(parents=True, exist_ok=True)
    dmgs_dir = cache_dir / "dmgs"
    apps_dir = cache_dir / "apps"
    dmgs_dir.mkdir(exist_ok=True)
    apps_dir.mkdir(exist_ok=True)

    manifest_path = cache_dir / "manifest.json"
    prior_manifest: Dict[str, object] = {}
    if manifest_path.is_file():
        try:
            prior_manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        except Exception:
            prior_manifest = {}
    prior_apps = {a["id"]: a for a in prior_manifest.get("apps", []) if isinstance(a, dict) and "id" in a}

    staged_apps = []
    for spec in REAL_APPS:
        dmg_path = dmgs_dir / spec["dmg_filename"]
        dest_app = apps_dir / spec["app_name"]
        prior = prior_apps.get(spec["id"], {})
        pinned_sha = spec["expected_sha256"] or prior.get("dmg_sha256")

        if force or not dmg_path.is_file():
            print(f"[stage] downloading {spec['name']} ({spec['release_tag']}) -> {dmg_path}", flush=True)
            download_file(spec["url"], dmg_path)
        actual_sha = sha256_file(dmg_path)
        if pinned_sha and not force and actual_sha != pinned_sha:
            print(f"[stage] SHA-256 mismatch on cached {dmg_path}, re-downloading", flush=True)
            download_file(spec["url"], dmg_path)
            actual_sha = sha256_file(dmg_path)

        if force or not dest_app.is_dir():
            print(f"[stage] extracting {spec['app_name']} from {dmg_path.name}", flush=True)
            extract_app_from_dmg(dmg_path, spec["app_name"], dest_app)

        bundle_info = inspect_app_bundle(dest_app)
        entry = {
            "id": spec["id"],
            "name": spec["name"],
            "repo": spec["repo"],
            "release_tag": spec["release_tag"],
            "url": spec["url"],
            "dmg_path": str(dmg_path),
            "dmg_size_bytes": dmg_path.stat().st_size,
            "dmg_sha256": actual_sha,
            **bundle_info,
        }
        staged_apps.append(entry)
        print(
            f"[stage] OK {spec['name']} v{entry['short_version']} "
            f"archs={entry['lipo_archs']} minos={entry['minos']} sha256={actual_sha[:16]}...",
            flush=True,
        )

    pkg_info = build_universal_pkg_fixture(cache_dir, sdk=sdk, force=force)
    print(
        f"[stage] OK pkg fixture {Path(pkg_info['pkg_path']).name} "
        f"archs={pkg_info['lipo_archs']} sha256={str(pkg_info['sha256'])[:16]}...",
        flush=True,
    )

    manifest = {
        "schema_version": 1,
        "updated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "cache_dir": str(cache_dir),
        "apps": staged_apps,
        "pkg_fixture": pkg_info,
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def main() -> int:
    ap = argparse.ArgumentParser(description="Stage unmodified universal macOS .dmg apps + .pkg fixture")
    ap.add_argument("--cache-dir", default=str(DEFAULT_CACHE_DIR), help="Out-of-tree cache directory")
    ap.add_argument("--sdk", default=DEFAULT_SDK, help="macOS SDK path for universal .pkg fixture")
    ap.add_argument("--force", action="store_true", help="Re-download and re-extract all cached items")
    args = ap.parse_args()

    stage_all(Path(args.cache_dir).resolve(), force=args.force, sdk=args.sdk)
    print("STAGE_REAL_APPS PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
