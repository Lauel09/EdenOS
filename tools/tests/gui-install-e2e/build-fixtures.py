#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build real stock-SDK universal (arm64 + x86_64) Cocoa .app fixtures and
.dmg / nested-.pkg-.dmg / standalone .mpkg archives for HB-P7-gui-app-install-gate.sh.
"""

import argparse
import base64
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

APP_OBJC_SRC = r'''
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSBundle *bundle = [NSBundle mainBundle];
        NSDictionary *info = [bundle infoDictionary];
        NSString *bid = [info objectForKey:@"CFBundleIdentifier"] ?: @"unknown";
        NSString *name = [info objectForKey:@"CFBundleName"] ?: @"unknown";
        NSString *ver = [info objectForKey:@"CFBundleShortVersionString"] ?: @"0.0";
        NSString *resPath = [bundle resourcePath] ?: @"";
        NSFileManager *fm = [NSFileManager defaultManager];

        BOOL hasData = [fm fileExistsAtPath:[resPath stringByAppendingPathComponent:@"data.txt"]];
        BOOL hasLink = [fm fileExistsAtPath:[resPath stringByAppendingPathComponent:@"link.txt"]];
        BOOL hasStale = [fm fileExistsAtPath:[resPath stringByAppendingPathComponent:@"stale_v1.txt"]];
        BOOL hasV2 = [fm fileExistsAtPath:[resPath stringByAppendingPathComponent:@"v2_marker.txt"]];

        /* Exercise AppKit/Foundation class loading without hanging on event loop */
        NSColor *accent = [NSColor colorWithCalibratedRed:0.12 green:0.48 blue:0.94 alpha:1.0];
        double r = [accent redComponent];

        printf("E2E_APP_PARITY id=%s name=%s ver=%s data=%d link=%d stale=%d v2=%d color=%.2f\n",
               [bid UTF8String], [name UTF8String], [ver UTF8String],
               hasData ? 1 : 0, hasLink ? 1 : 0, hasStale ? 1 : 0, hasV2 ? 1 : 0, r);
        fflush(stdout);
    }
    return 0;
}
'''

CLI_C_SRC = r'''
#include <stdio.h>
int main(void) {
    printf("E2E_CLI_PARITY tool=eden-dist-cli ver=1.0 status=ok\n");
    return 0;
}
'''


def run(cmd, **kwargs):
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kwargs)
    if res.returncode != 0:
        raise RuntimeError(f"Command failed ({res.returncode}): {' '.join(cmd)}\nstdout: {res.stdout}\nstderr: {res.stderr}")
    return res


def compile_universal_cocoa(src_path: Path, out_bin: Path, sdk: str, arches):
    slices = []
    for arch in arches:
        sl = out_bin.parent / f"{out_bin.name}.{arch}"
        run([
            "/usr/bin/clang", "-x", "objective-c", "-fobjc-arc",
            "-arch", arch, "-O2", "-mmacosx-version-min=10.15",
            "-isysroot", sdk,
            str(src_path),
            "-framework", "Cocoa",
            "-o", str(sl),
        ])
        slices.append(sl)
    if len(slices) == 1:
        shutil.move(str(slices[0]), str(out_bin))
    else:
        run(["/usr/bin/lipo", "-create", *[str(s) for s in slices], "-output", str(out_bin)])
        for s in slices:
            s.unlink()
    os.chmod(out_bin, 0o755)


def compile_universal_c(src_path: Path, out_bin: Path, sdk: str, arches):
    slices = []
    for arch in arches:
        sl = out_bin.parent / f"{out_bin.name}.{arch}"
        run([
            "/usr/bin/clang",
            "-arch", arch, "-O2", "-mmacosx-version-min=10.15",
            "-isysroot", sdk,
            str(src_path),
            "-o", str(sl),
        ])
        slices.append(sl)
    if len(slices) == 1:
        shutil.move(str(slices[0]), str(out_bin))
    else:
        run(["/usr/bin/lipo", "-create", *[str(s) for s in slices], "-output", str(out_bin)])
        for s in slices:
            s.unlink()
    os.chmod(out_bin, 0o755)


def write_info_plist(plist_path: Path, bundle_id: str, name: str, version: str):
    plist_path.write_text(f'''<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>{bundle_id}</string>
    <key>CFBundleName</key><string>{name}</string>
    <key>CFBundleExecutable</key><string>{name}</string>
    <key>CFBundleShortVersionString</key><string>{version}</string>
    <key>CFBundleVersion</key><string>{version}</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>NSPrincipalClass</key><string>NSApplication</string>
</dict>
</plist>
''', encoding="utf-8")


def build_app_bundle(dest_dir: Path, name: str, bundle_id: str, version: str,
                     bin_src: Path, include_stale: bool = False, include_v2: bool = False) -> Path:
    app = dest_dir / f"{name}.app"
    macos = app / "Contents" / "MacOS"
    res = app / "Contents" / "Resources"
    macos.mkdir(parents=True, exist_ok=True)
    res.mkdir(parents=True, exist_ok=True)

    exe = macos / name
    shutil.copy2(bin_src, exe)
    os.chmod(exe, 0o755)

    write_info_plist(app / "Contents" / "Info.plist", bundle_id, name, version)
    (res / "data.txt").write_text(f"{name} v{version} payload\n", encoding="utf-8")
    link = res / "link.txt"
    if link.exists() or link.is_symlink():
        link.unlink()
    os.symlink("data.txt", link)
    if include_stale:
        (res / "stale_v1.txt").write_text("stale v1 resource\n", encoding="utf-8")
    if include_v2:
        (res / "v2_marker.txt").write_text("v2 upgraded resource\n", encoding="utf-8")
    return app


def pack_udzo_dmg(hfs_path: Path, dmg_path: Path, part_name: str = "disk image (Apple_HFS : 1)"):
    raw = hfs_path.read_bytes()
    rem = len(raw) % 512
    if rem:
        raw += b"\x00" * (512 - rem)
    total_sectors = len(raw) // 512

    chunk_sectors = 256
    data_fork = bytearray()
    runs = []
    sec = 0
    while sec < total_sectors:
        cnt = min(chunk_sectors, total_sectors - sec)
        chunk = raw[sec * 512 : (sec + cnt) * 512]
        comp = zlib.compress(chunk, 6)
        runs.append((0x80000005, 0, sec, cnt, len(data_fork), len(comp)))
        data_fork.extend(comp)
        sec += cnt
    runs.append((0xFFFFFFFF, 0, total_sectors, 0, len(data_fork), 0))

    mish = bytearray(204)
    mish[0:4] = b"mish"
    struct.pack_into(">I", mish, 4, 1)
    struct.pack_into(">Q", mish, 8, 0)
    struct.pack_into(">Q", mish, 16, total_sectors)
    struct.pack_into(">Q", mish, 24, 0)
    struct.pack_into(">I", mish, 32, 0)
    struct.pack_into(">I", mish, 36, 0)
    struct.pack_into(">I", mish, 200, len(runs))
    for rtype, rcomment, s_num, s_cnt, c_off, c_len in runs:
        mish.extend(struct.pack(">IIQQQQ", rtype, rcomment, s_num, s_cnt, c_off, c_len))

    b64 = base64.b64encode(bytes(mish)).decode("ascii")
    xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
        '<plist version="1.0">\n<dict>\n'
        '  <key>resource-fork</key>\n  <dict>\n'
        '    <key>blkx</key>\n    <array>\n      <dict>\n'
        f'        <key>Name</key><string>{part_name}</string>\n'
        '        <key>ID</key><string>0</string>\n'
        f'        <key>Data</key><data>{b64}</data>\n'
        '      </dict>\n    </array>\n  </dict>\n'
        '</dict>\n</plist>\n'
    ).encode("utf-8")

    data_len = len(data_fork)
    koly = bytearray(512)
    koly[0:4] = b"koly"
    struct.pack_into(">I", koly, 4, 4)
    struct.pack_into(">I", koly, 8, 512)
    struct.pack_into(">I", koly, 12, 1)
    struct.pack_into(">Q", koly, 24, 0)
    struct.pack_into(">Q", koly, 32, data_len)
    struct.pack_into(">Q", koly, 216, data_len)
    struct.pack_into(">Q", koly, 224, len(xml))
    struct.pack_into(">Q", koly, 492, total_sectors)

    with open(dmg_path, "wb") as f:
        f.write(data_fork)
        f.write(xml)
        f.write(koly)


def build_udzo_dmg(repo_root: Path, src_folder: Path, volname: str, out_dmg: Path, work_dir: Path):
    # Try native Apple hdiutil first; fall back to EdenOS hfs.py + UDZO packer in sandboxed environments
    res = subprocess.run([
        "/usr/bin/hdiutil", "create",
        "-volname", volname,
        "-srcfolder", str(src_folder),
        "-ov", "-fs", "HFS+", "-format", "UDZO",
        str(out_dmg),
    ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if res.returncode == 0 and out_dmg.is_file():
        return "hdiutil"

    hfs_img = work_dir / f"{volname}.hfs"
    run([
        sys.executable, str(repo_root / "tools" / "image" / "hfs.py"), "build",
        "--root", str(src_folder),
        "--label", volname,
        "--partition", "none",
        "--free-mb", "2",
        "--hfsplus",
        "-o", str(hfs_img),
    ])
    pack_udzo_dmg(hfs_img, out_dmg)
    hfs_img.unlink(missing_ok=True)
    return "udzo-hfsplus"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo-root", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--sdk", default="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk")
    args = ap.parse_args()

    repo = Path(args.repo_root).resolve()
    out = Path(args.out).resolve()
    work = out / "work"
    pkg_out = out / "fixtures"
    apps_ref = out / "host_apps"
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(pkg_out, ignore_errors=True)
    shutil.rmtree(apps_ref, ignore_errors=True)
    work.mkdir(parents=True)
    pkg_out.mkdir(parents=True)
    apps_ref.mkdir(parents=True)

    app_src = work / "app_main.m"
    app_src.write_text(APP_OBJC_SRC, encoding="utf-8")
    cli_src = work / "cli_main.c"
    cli_src.write_text(CLI_C_SRC, encoding="utf-8")

    # Compile universal (arm64 + x86_64) stock-SDK Cocoa binary + thin wrong-arch binaries
    univ_bin = work / "cocoa_univ"
    arm64_only_bin = work / "cocoa_arm64_only"
    x86_64_only_bin = work / "cocoa_x86_64_only"
    cli_univ_bin = work / "cli_univ"

    compile_universal_cocoa(app_src, univ_bin, args.sdk, ["arm64", "x86_64"])
    compile_universal_cocoa(app_src, arm64_only_bin, args.sdk, ["arm64"])
    compile_universal_cocoa(app_src, x86_64_only_bin, args.sdk, ["x86_64"])
    compile_universal_c(cli_src, cli_univ_bin, args.sdk, ["arm64", "x86_64"])

    # --- Flow 1: Direct .dmg (v1.0) with /Applications symlink ---
    f1_dir = work / "f1_src"
    f1_dir.mkdir()
    app_f1_v1 = build_app_bundle(f1_dir, "EdenDMGApp", "org.edenos.e2e.EdenDMGApp", "1.0",
                                 univ_bin, include_stale=True, include_v2=False)
    os.symlink("/Applications", f1_dir / "Applications")
    dmg_method = build_udzo_dmg(repo, f1_dir, "EdenDMGApp", pkg_out / "EdenDMGApp-v1.dmg", work)
    shutil.copytree(app_f1_v1, apps_ref / "EdenDMGApp-v1.app", symlinks=True)

    # --- Flow 5a: Direct .dmg upgrade (v2.0, no stale_v1.txt, has v2_marker.txt) ---
    f5a_dir = work / "f5a_src"
    f5a_dir.mkdir()
    app_f1_v2 = build_app_bundle(f5a_dir, "EdenDMGApp", "org.edenos.e2e.EdenDMGApp", "2.0",
                                 univ_bin, include_stale=False, include_v2=True)
    os.symlink("/Applications", f5a_dir / "Applications")
    build_udzo_dmg(repo, f5a_dir, "EdenDMGAppV2", pkg_out / "EdenDMGApp-v2.dmg", work)
    shutil.copytree(app_f1_v2, apps_ref / "EdenDMGApp-v2.app", symlinks=True)

    # --- Flow 2: Nested .pkg inside .dmg (v1.0, NO top-level .app) ---
    f2_pkg_root = work / "f2_pkg_root"
    f2_pkg_scripts = work / "f2_pkg_scripts"
    f2_pkg_root.mkdir()
    f2_pkg_scripts.mkdir()
    app_f2_v1 = build_app_bundle(f2_pkg_root, "EdenNestedApp", "org.edenos.e2e.EdenNestedApp", "1.0",
                                 univ_bin, include_stale=True, include_v2=False)
    shutil.copytree(app_f2_v1, apps_ref / "EdenNestedApp-v1.app", symlinks=True)

    post_f2 = f2_pkg_scripts / "postinstall"
    post_f2.write_text("#!/bin/sh\nprintf 'NESTED_POSTINSTALL ver=1.0 dst=%s\\n' \"$2\" > /tmp/p7-e2e-nested-post.log\nexit 0\n", encoding="utf-8")
    os.chmod(post_f2, 0o755)

    f2_dmg_src = work / "f2_dmg_src"
    f2_dmg_src.mkdir()
    run([
        "/usr/bin/pkgbuild",
        "--root", str(f2_pkg_root),
        "--scripts", str(f2_pkg_scripts),
        "--identifier", "org.edenos.e2e.EdenNestedApp",
        "--version", "1.0",
        "--install-location", "/Applications",
        str(f2_dmg_src / "EdenNestedApp.pkg"),
    ])
    build_udzo_dmg(repo, f2_dmg_src, "EdenNestedPkg", pkg_out / "EdenNestedPkg.dmg", work)

    # --- Flow 5b: .pkg upgrade (v2.0) for EdenNestedApp ---
    f5b_pkg_root = work / "f5b_pkg_root"
    f5b_pkg_scripts = work / "f5b_pkg_scripts"
    f5b_pkg_root.mkdir()
    f5b_pkg_scripts.mkdir()
    app_f2_v2 = build_app_bundle(f5b_pkg_root, "EdenNestedApp", "org.edenos.e2e.EdenNestedApp", "2.0",
                                 univ_bin, include_stale=False, include_v2=True)
    shutil.copytree(app_f2_v2, apps_ref / "EdenNestedApp-v2.app", symlinks=True)

    post_f5b = f5b_pkg_scripts / "postinstall"
    post_f5b.write_text("#!/bin/sh\nprintf 'NESTED_POSTINSTALL ver=2.0 dst=%s\\n' \"$2\" > /tmp/p7-e2e-nested-post.log\nexit 0\n", encoding="utf-8")
    os.chmod(post_f5b, 0o755)

    run([
        "/usr/bin/pkgbuild",
        "--root", str(f5b_pkg_root),
        "--scripts", str(f5b_pkg_scripts),
        "--identifier", "org.edenos.e2e.EdenNestedApp",
        "--version", "2.0",
        "--install-location", "/Applications",
        str(pkg_out / "EdenNestedApp-v2.pkg"),
    ])

    # --- Flow 3: Standalone Distribution .mpkg (App + CLI + preinstall/postinstall) ---
    f3_app_root = work / "f3_app_root"
    f3_app_scripts = work / "f3_app_scripts"
    f3_cli_root = work / "f3_cli_root"
    f3_pkgs = work / "f3_pkgs"
    f3_res = work / "f3_res"
    for d in (f3_app_root, f3_app_scripts, f3_cli_root, f3_pkgs, f3_res):
        d.mkdir()

    app_f3 = build_app_bundle(f3_app_root, "EdenDistApp", "org.edenos.e2e.EdenDistApp", "1.0",
                              univ_bin, include_stale=False, include_v2=False)
    shutil.copytree(app_f3, apps_ref / "EdenDistApp.app", symlinks=True)

    shutil.copy2(cli_univ_bin, f3_cli_root / "eden-dist-cli")
    os.chmod(f3_cli_root / "eden-dist-cli", 0o755)
    shutil.copy2(cli_univ_bin, apps_ref / "eden-dist-cli")

    pre_f3 = f3_app_scripts / "preinstall"
    pre_f3.write_text("#!/bin/sh\nprintf 'DIST_PREINSTALL dst=%s\\n' \"$2\" > /tmp/p7-e2e-dist-pre.log\nexit 0\n", encoding="utf-8")
    post_f3 = f3_app_scripts / "postinstall"
    post_f3.write_text("#!/bin/sh\nprintf 'DIST_POSTINSTALL dst=%s\\n' \"$2\" > /tmp/p7-e2e-dist-post.log\nexit 0\n", encoding="utf-8")
    os.chmod(pre_f3, 0o755)
    os.chmod(post_f3, 0o755)

    run([
        "/usr/bin/pkgbuild",
        "--root", str(f3_app_root),
        "--scripts", str(f3_app_scripts),
        "--identifier", "org.edenos.e2e.EdenDistApp",
        "--version", "1.0",
        "--install-location", "/Applications",
        str(f3_pkgs / "EdenDistApp.pkg"),
    ])
    run([
        "/usr/bin/pkgbuild",
        "--root", str(f3_cli_root),
        "--identifier", "org.edenos.e2e.EdenDistCLI",
        "--version", "1.0",
        "--install-location", "/usr/local/bin",
        str(f3_pkgs / "EdenDistCLI.pkg"),
    ])

    (f3_res / "Welcome.txt").write_text("Welcome to EdenSuite E2E Distribution Installer.\n", encoding="utf-8")
    dist_xml = work / "Distribution.xml"
    dist_xml.write_text('''<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="1">
    <title>EdenSuiteE2E</title>
    <welcome file="Welcome.txt"/>
    <choices-outline>
        <line choice="choice_app"/>
        <line choice="choice_cli"/>
    </choices-outline>
    <choice id="choice_app" title="EdenDistApp">
        <pkg-ref id="org.edenos.e2e.EdenDistApp"/>
    </choice>
    <choice id="choice_cli" title="EdenDistCLI">
        <pkg-ref id="org.edenos.e2e.EdenDistCLI"/>
    </choice>
    <pkg-ref id="org.edenos.e2e.EdenDistApp" version="1.0" installKBytes="96">#EdenDistApp.pkg</pkg-ref>
    <pkg-ref id="org.edenos.e2e.EdenDistCLI" version="1.0" installKBytes="32">#EdenDistCLI.pkg</pkg-ref>
</installer-gui-script>
''', encoding="utf-8")

    run([
        "/usr/bin/productbuild",
        "--distribution", str(dist_xml),
        "--package-path", str(f3_pkgs),
        "--resources", str(f3_res),
        str(pkg_out / "EdenSuiteDist.mpkg"),
    ])

    # --- Flow 4: Wrong-arch-only .dmg fixtures (x86_64-only for arm64, arm64-only for amd64) ---
    f4_arm = work / "f4_for_arm64"
    f4_arm.mkdir()
    build_app_bundle(f4_arm, "WrongArchApp", "org.edenos.e2e.WrongArchApp", "1.0", x86_64_only_bin)
    build_udzo_dmg(repo, f4_arm, "WrongArchForArm64", pkg_out / "WrongArch-for-arm64.dmg", work)

    f4_amd = work / "f4_for_amd64"
    f4_amd.mkdir()
    build_app_bundle(f4_amd, "WrongArchApp", "org.edenos.e2e.WrongArchApp", "1.0", arm64_only_bin)
    build_udzo_dmg(repo, f4_amd, "WrongArchForAmd64", pkg_out / "WrongArch-for-amd64.dmg", work)

    # Record host parity outputs by running each universal app natively on macOS host
    parity_lines = []
    for label, exe in [
        ("FLOW1_V1", apps_ref / "EdenDMGApp-v1.app" / "Contents" / "MacOS" / "EdenDMGApp"),
        ("FLOW1_V2", apps_ref / "EdenDMGApp-v2.app" / "Contents" / "MacOS" / "EdenDMGApp"),
        ("FLOW2_V1", apps_ref / "EdenNestedApp-v1.app" / "Contents" / "MacOS" / "EdenNestedApp"),
        ("FLOW2_V2", apps_ref / "EdenNestedApp-v2.app" / "Contents" / "MacOS" / "EdenNestedApp"),
        ("FLOW3_APP", apps_ref / "EdenDistApp.app" / "Contents" / "MacOS" / "EdenDistApp"),
        ("FLOW3_CLI", apps_ref / "eden-dist-cli"),
    ]:
        r = run([str(exe)])
        line = r.stdout.strip()
        parity_lines.append(f"{label}={line}")

    (out / "host-parity.txt").write_text("\n".join(parity_lines) + "\n", encoding="utf-8")
    shutil.rmtree(work, ignore_errors=True)
    print(f"FIXTURES_READY dmg_method={dmg_method} dir={pkg_out}")


if __name__ == "__main__":
    main()
