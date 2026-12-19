#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
build-corpus.py -- Build and package all 10 unmodified stock-SDK macOS .app
bundles for W-real-app-corpus (CORPUS-APP-10).

Every compiled .app is built strictly with host Apple /usr/bin/clang or
xcrun swiftc against Apple MacOSX.sdk (ZERO EdenOS headers or flags).
"""

import argparse
import base64
import os
import plistlib
import shutil
import struct
import subprocess
import sys
import zlib


def run(cmd, env=None):
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    if res.returncode != 0:
        sys.stderr.write(f"CMD FAILED ({res.returncode}): {' '.join(cmd)}\n")
        if res.stdout:
            sys.stderr.write(res.stdout + "\n")
        if res.stderr:
            sys.stderr.write(res.stderr + "\n")
        sys.exit(res.returncode)
    return res.stdout.strip()


def put_vint32(v: int) -> bytes:
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v == 0:
            out.append(b | 0x80)
            break
        out.append(b)
    return bytes(out)


class NibArchiveWriter:
    """Clean-room Apple NIBArchive (version 1, coder 9) binary serializer."""

    def __init__(self):
        self.classes = []
        self.class_map = {}
        self.keys = []
        self.key_map = {}
        self.objects = []

    def add_class(self, name: str, fallbacks=None) -> int:
        if name in self.class_map:
            return self.class_map[name]
        idx = len(self.classes)
        self.classes.append((name, list(fallbacks or [])))
        self.class_map[name] = idx
        return idx

    def add_key(self, key: str) -> int:
        if key in self.key_map:
            return self.key_map[key]
        idx = len(self.keys)
        self.keys.append(key)
        self.key_map[key] = idx
        return idx

    def add_object(self, class_name: str, fallbacks=None) -> int:
        cidx = self.add_class(class_name, fallbacks)
        oidx = len(self.objects)
        self.objects.append([cidx, []])
        return oidx

    def put_int(self, oidx: int, key: str, val: int):
        kidx = self.add_key(key)
        if -128 <= val <= 127:
            self.objects[oidx][1].append((kidx, 0, struct.pack("<b", val)))
        elif -32768 <= val <= 32767:
            self.objects[oidx][1].append((kidx, 1, struct.pack("<h", val)))
        elif -2147483648 <= val <= 2147483647:
            self.objects[oidx][1].append((kidx, 2, struct.pack("<i", val)))
        else:
            self.objects[oidx][1].append((kidx, 3, struct.pack("<q", val)))

    def put_bool(self, oidx: int, key: str, val: bool):
        kidx = self.add_key(key)
        self.objects[oidx][1].append((kidx, 5 if val else 4, b""))

    def put_bytes(self, oidx: int, key: str, data: bytes):
        kidx = self.add_key(key)
        self.objects[oidx][1].append((kidx, 8, put_vint32(len(data)) + data))

    def put_ref(self, oidx: int, key: str, target_oidx: int):
        kidx = self.add_key(key)
        self.objects[oidx][1].append((kidx, 10, struct.pack("<I", target_oidx)))

    def add_string(self, text: str) -> int:
        oidx = self.add_object("NSString")
        self.put_bytes(oidx, "NS.bytes", text.encode("utf-8"))
        return oidx

    def add_array(self, items, mutable=False) -> int:
        oidx = self.add_object("NSMutableArray" if mutable else "NSArray")
        self.put_bool(oidx, "NSInlinedValue", True)
        for item_oidx in items:
            self.put_ref(oidx, "UINibEncoderEmptyKey", item_oidx)
        return oidx

    def add_set(self, items, mutable=True) -> int:
        oidx = self.add_object("NSMutableSet" if mutable else "NSSet")
        self.put_bool(oidx, "NSInlinedValue", True)
        for item_oidx in items:
            self.put_ref(oidx, "UINibEncoderEmptyKey", item_oidx)
        return oidx

    def finish(self) -> bytes:
        obj_buf = bytearray()
        val_buf = bytearray()
        val_cursor = 0
        for cidx, vals in self.objects:
            obj_buf += put_vint32(cidx)
            obj_buf += put_vint32(val_cursor)
            obj_buf += put_vint32(len(vals))
            for kidx, tcode, payload in vals:
                val_buf += put_vint32(kidx)
                val_buf.append(tcode)
                val_buf += payload
                val_cursor += 1
        key_buf = bytearray()
        for k in self.keys:
            kb = k.encode("utf-8")
            key_buf += put_vint32(len(kb)) + kb
        cls_buf = bytearray()
        for name, fallbacks in self.classes:
            nb = name.encode("utf-8") + b"\x00"
            cls_buf += put_vint32(len(nb)) + put_vint32(len(fallbacks))
            for fb in fallbacks:
                cls_buf += struct.pack("<I", fb)
            cls_buf += nb
        header_len = 50
        objects_off = header_len
        keys_off = objects_off + len(obj_buf)
        values_off = keys_off + len(key_buf)
        classes_off = values_off + len(val_buf)
        header = b"NIBArchive" + struct.pack(
            "<10I", 1, 9, len(self.objects), objects_off,
            len(self.keys), keys_off, val_cursor, values_off,
            len(self.classes), classes_off,
        )
        return header + bytes(obj_buf) + bytes(key_buf) + bytes(val_buf) + bytes(cls_buf)


def build_nib_storyboardc(sb_dir: str, vc_class_name: str, win_title: str):
    os.makedirs(sb_dir, exist_ok=True)
    # MainMenu.nib
    wm = NibArchiveWriter()
    rw = wm.add_object("NSObject")
    ib = wm.add_object("NSIBObjectData")
    wm.put_ref(rw, "IB.objectdata", ib)
    owner = wm.add_object("NSCustomObject")
    wm.put_ref(owner, "NSClassName", wm.add_string("NSApplication"))
    wm.put_ref(ib, "NSRoot", owner)
    wm.put_ref(ib, "NSObjectsKeys", wm.add_array([owner]))
    wm.put_ref(ib, "NSObjectsValues", wm.add_array([owner]))
    with open(os.path.join(sb_dir, "MainMenu.nib"), "wb") as f:
        f.write(wm.finish())

    # WindowController-main.nib
    w = NibArchiveWriter()
    root_wrapper = w.add_object("NSObject")
    ib2 = w.add_object("NSIBObjectData")
    w.put_ref(root_wrapper, "IB.objectdata", ib2)
    w.put_int(root_wrapper, "IB.systemFontUpdateVersion", 1)

    owner2 = w.add_object("NSCustomObject")
    w.put_ref(owner2, "NSClassName", w.add_string("NSObject"))
    wc = w.add_object("NSWindowController")

    win = w.add_object("NSWindowTemplate")
    w.put_ref(win, "NSWindowTitle", w.add_string(win_title))
    w.put_ref(win, "NSWindowClass", w.add_string("NSWindow"))
    w.put_int(win, "NSWindowStyleMask", 15)
    w.put_int(win, "NSWindowBacking", 2)
    w.put_ref(win, "NSWindowRect", w.add_string("{{120, 120}, {480, 320}}"))
    w.put_ref(win, "NSScreenRect", w.add_string("{{0, 0}, {1280, 800}}"))
    w.put_ref(win, "NSMinSize", w.add_string("{200, 200}"))
    w.put_ref(win, "NSMaxSize", w.add_string("{10000000000000, 10000000000000}"))
    w.put_int(win, "NSWTFlags", 0)

    cv = w.add_object("NSView")
    w.put_ref(cv, "NSFrame", w.add_string("{{0, 0}, {480, 320}}"))
    w.put_ref(win, "NSWindowView", cv)

    vc = w.add_object("NSClassSwapper")
    w.put_ref(vc, "NSClassName", w.add_string(vc_class_name))
    w.put_ref(vc, "NSOriginalClassName", w.add_string("NSViewController"))
    w.put_int(vc, "showSeguePresentationStyle", 0)

    w.put_ref(wc, "IBWindowTemplate", win)
    w.put_ref(wc, "NSWindow", win)
    w.put_ref(wc, "IBWindowTemplateContentViewController", vc)
    w.put_int(wc, "showSeguePresentationStyle", 0)

    c_scene = w.add_object("NSNibOutletConnector")
    w.put_ref(c_scene, "NSLabel", w.add_string("sceneController"))
    w.put_ref(c_scene, "NSSource", owner2)
    w.put_ref(c_scene, "NSDestination", wc)

    c_win = w.add_object("NSNibOutletConnector")
    w.put_ref(c_win, "NSLabel", w.add_string("window"))
    w.put_ref(c_win, "NSSource", wc)
    w.put_ref(c_win, "NSDestination", win)

    c_cvc = w.add_object("NSNibOutletConnector")
    w.put_ref(c_cvc, "NSLabel", w.add_string("contentViewController"))
    w.put_ref(c_cvc, "NSSource", wc)
    w.put_ref(c_cvc, "NSDestination", vc)

    w.put_ref(ib2, "NSRoot", owner2)
    w.put_ref(ib2, "NSVisibleWindows", w.add_set([], mutable=True))
    w.put_ref(ib2, "NSConnections", w.add_array([c_scene, c_win, c_cvc], mutable=True))
    w.put_ref(ib2, "NSObjectsKeys", w.add_array([owner2, wc, win, cv, vc]))
    w.put_ref(ib2, "NSObjectsValues", w.add_array([owner2, owner2, owner2, win, owner2]))
    w.put_ref(ib2, "NSOidsKeys", w.add_array([]))
    w.put_ref(ib2, "NSOidsValues", w.add_array([]))
    w.put_int(ib2, "NSNextOid", 10)
    with open(os.path.join(sb_dir, "WindowController-main.nib"), "wb") as f:
        f.write(w.finish())

    sb_info = {
        "NSStoryboardVersion": 1,
        "NSStoryboardMainMenu": "MainMenu",
        "NSStoryboardDesignatedEntryPointIdentifier": "WindowController-main",
        "NSViewControllerIdentifiersToNibNames": {
            "MainMenu": "MainMenu",
            "WindowController-main": "WindowController-main",
        },
    }
    with open(os.path.join(sb_dir, "Info.plist"), "wb") as f:
        plistlib.dump(sb_info, f, fmt=plistlib.FMT_BINARY)


def write_bundle(app_dir: str, exe_name: str, bundle_id: str, version: str, extra_plist=None):
    macos_dir = os.path.join(app_dir, "Contents", "MacOS")
    res_dir = os.path.join(app_dir, "Contents", "Resources")
    os.makedirs(macos_dir, exist_ok=True)
    os.makedirs(res_dir, exist_ok=True)
    info = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleExecutable": exe_name,
        "CFBundleIdentifier": bundle_id,
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": exe_name,
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": "1",
        "LSMinimumSystemVersion": "11.0",
        "NSPrincipalClass": "NSApplication",
    }
    if extra_plist:
        info.update(extra_plist)
    with open(os.path.join(app_dir, "Contents", "Info.plist"), "wb") as f:
        plistlib.dump(info, f, fmt=plistlib.FMT_XML)
    return os.path.join(macos_dir, exe_name), res_dir


def verify_binary(bin_path: str, expected_arch: str):
    got = run(["lipo", "-archs", bin_path])
    if got != expected_arch:
        raise RuntimeError(f"arch mismatch for {bin_path}: got={got} expected={expected_arch}")
    deps = run(["otool", "-L", bin_path])
    for line in deps.splitlines()[1:]:
        if "/opt/homebrew" in line or "/usr/local" in line:
            raise RuntimeError(f"forbidden dependency in {bin_path}: {line}")


def pack_udzo_dmg(hfs_path: str, dmg_path: str, part_name: str = "disk image (Apple_HFS : 1)"):
    raw = open(hfs_path, "rb").read()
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
    struct.pack_into(">Q", mish, 16, total_sectors)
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
    struct.pack_into(">Q", koly, 32, data_len)
    struct.pack_into(">Q", koly, 216, data_len)
    struct.pack_into(">Q", koly, 224, len(xml))
    struct.pack_into(">Q", koly, 492, total_sectors)

    with open(dmg_path, "wb") as f:
        f.write(data_fork)
        f.write(xml)
        f.write(koly)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--arch", required=True, choices=["arm64", "x86_64"])
    ap.add_argument("--out", required=True)
    ap.add_argument("--sdk", default="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk")
    ap.add_argument("--repo-root", required=True)
    args = ap.parse_args()

    arch = args.arch
    out = os.path.abspath(args.out)
    sdk = args.sdk
    repo = os.path.abspath(args.repo_root)
    corpus_src = os.path.join(repo, "tools", "tests", "corpus-app-10")
    build_root = os.path.abspath(os.path.join(repo, "..", "build"))

    apps_dir = os.path.join(out, "apps")
    pkgs_dir = os.path.join(out, "packages")
    bin_dir = os.path.join(out, "bin")
    for d in (apps_dir, pkgs_dir, bin_dir):
        if os.path.exists(d):
            shutil.rmtree(d)
        os.makedirs(d, exist_ok=True)

    # Helper: stock-SDK corpus-lsreg
    lsreg_bin = os.path.join(bin_dir, "corpus-lsreg")
    run([
        "/usr/bin/clang", "-arch", arch, "-O2", "-isysroot", sdk,
        "-mmacosx-version-min=11.0",
        "-framework", "CoreFoundation", "-framework", "CoreServices",
        os.path.join(corpus_src, "lsreg.c"), "-o", lsreg_bin,
    ])
    run(["codesign", "-f", "-s", "-", lsreg_bin])
    verify_binary(lsreg_bin, arch)

    # 01-alacritty: unmodified upstream universal Alacritty.app v0.17.0
    ala_dst = os.path.join(apps_dir, "Alacritty.app")
    ala_uni = os.path.join(build_root, "tmp", "alacritty-universal", "Alacritty", "Alacritty.app")
    ala_sys = os.path.join(build_root, f"sysroot-{'arm64' if arch == 'arm64' else 'amd64'}", "Applications", "Alacritty.app")
    if os.path.isdir(ala_uni):
        shutil.copytree(ala_uni, ala_dst, symlinks=True)
        ala_bin = os.path.join(ala_dst, "Contents", "MacOS", "alacritty")
        arches = run(["lipo", "-archs", ala_bin]).split()
        if len(arches) > 1:
            tmp_thin = ala_bin + ".thin"
            run(["lipo", "-thin", arch, ala_bin, "-output", tmp_thin])
            os.replace(tmp_thin, ala_bin)
            os.chmod(ala_bin, 0o755)
    elif os.path.isdir(ala_sys):
        shutil.copytree(ala_sys, ala_dst, symlinks=True)
        ala_bin = os.path.join(ala_dst, "Contents", "MacOS", "alacritty")
    else:
        raise RuntimeError("Upstream Alacritty.app not found in build/tmp or sysroot")
    verify_binary(ala_bin, arch)

    # Helper for clang-compiled stock-SDK apps
    def build_clang_app(app_name, exe_name, bundle_id, version, src_rel, frameworks, extra_flags=None, extra_plist=None):
        app_path = os.path.join(apps_dir, app_name)
        exe_path, res_dir = write_bundle(app_path, exe_name, bundle_id, version, extra_plist)
        cmd = [
            "/usr/bin/clang", "-arch", arch, "-O2", "-Wall", "-Wextra",
            "-isysroot", sdk, "-mmacosx-version-min=11.0",
        ]
        if extra_flags:
            cmd.extend(extra_flags)
        for fw in frameworks:
            cmd.extend(["-framework", fw])
        cmd.extend([os.path.join(corpus_src, src_rel), "-o", exe_path])
        run(cmd)
        os.chmod(exe_path, 0o755)
        run(["codesign", "-f", "-s", "-", exe_path])
        verify_binary(exe_path, arch)
        return app_path, exe_path, res_dir

    # 02-nib-autolayout
    _, _, nib_res = build_clang_app(
        "CorpusNibApp.app", "CorpusNibApp", "org.edenos.CorpusNibApp", "1.0.2",
        "apps/02-nib-autolayout/main.m", ["Cocoa", "QuartzCore"],
        extra_flags=["-fobjc-arc"],
        extra_plist={"NSMainStoryboardFile": "Main"},
    )
    build_nib_storyboardc(
        os.path.join(nib_res, "Main.storyboardc"),
        "CorpusNibViewController",
        "CorpusNibApp Window",
    )

    # 03-doc-calayer
    build_clang_app(
        "CorpusDocLayerApp.app", "CorpusDocLayerApp", "org.edenos.CorpusDocLayerApp", "1.0.3",
        "apps/03-doc-calayer/main.m", ["Cocoa", "QuartzCore"],
        extra_flags=["-fobjc-arc"],
    )

    # 04-swift6-cocoa (stock Apple swiftc)
    swift_app = os.path.join(apps_dir, "CorpusSwiftApp.app")
    swift_exe, _ = write_bundle(swift_app, "CorpusSwiftApp", "org.edenos.CorpusSwiftApp", "1.0.4")
    run([
        "xcrun", "swiftc", "-O", "-parse-as-library",
        "-sdk", sdk,
        "-target", f"{arch}-apple-macos13.0",
        os.path.join(corpus_src, "apps/04-swift6-cocoa/main.swift"),
        "-o", swift_exe,
    ])
    os.chmod(swift_exe, 0o755)
    run(["codesign", "-f", "-s", "-", swift_exe])
    verify_binary(swift_exe, arch)

    # 05-metal-compute
    build_clang_app(
        "CorpusMetalApp.app", "CorpusMetalApp", "org.edenos.CorpusMetalApp", "1.0.5",
        "apps/05-metal-compute/main.m", ["Foundation", "Metal", "IOSurface"],
        extra_flags=["-fobjc-arc"],
    )

    # 06-opengl-fbo
    build_clang_app(
        "CorpusOpenGLApp.app", "CorpusOpenGLApp", "org.edenos.CorpusOpenGLApp", "1.0.6",
        "apps/06-opengl-fbo/main.m", ["OpenGL"],
        extra_flags=["-Wno-deprecated-declarations"],
    )

    # 07-graphics-imageio
    build_clang_app(
        "CorpusGraphicsApp.app", "CorpusGraphicsApp", "org.edenos.CorpusGraphicsApp", "1.0.7",
        "apps/07-graphics-imageio/main.m", ["Foundation", "CoreGraphics", "CoreText", "ImageIO"],
        extra_flags=["-fobjc-arc"],
    )

    # 08-audio-media
    build_clang_app(
        "CorpusMediaApp.app", "CorpusMediaApp", "org.edenos.CorpusMediaApp", "1.0.8",
        "apps/08-audio-media/main.c", ["CoreAudio", "AudioToolbox", "CoreMedia", "CoreFoundation"],
    )

    # 09-dmg-netsec + pack into UDZO .dmg
    netsec_app, _, _ = build_clang_app(
        "CorpusNetSecApp.app", "CorpusNetSecApp", "org.edenos.CorpusNetSecApp", "1.0.9",
        "apps/09-dmg-netsec/main.m", ["Foundation", "Security", "CFNetwork"],
        extra_flags=["-fobjc-arc", "-Wno-deprecated-declarations"],
    )
    dmg_stage = os.path.join(out, "dmg-stage")
    if os.path.exists(dmg_stage):
        shutil.rmtree(dmg_stage)
    os.makedirs(dmg_stage, exist_ok=True)
    shutil.copytree(netsec_app, os.path.join(dmg_stage, "CorpusNetSecApp.app"), symlinks=True)
    hfs_img = os.path.join(out, "CorpusNetSecApp.hfs")
    dmg_path = os.path.join(pkgs_dir, "CorpusNetSecApp.dmg")
    run([
        sys.executable, os.path.join(repo, "tools", "image", "hfs.py"), "build",
        "--root", dmg_stage, "--label", "CorpusNetSec",
        "--partition", "none", "--free-mb", "1", "--hfsplus",
        "-o", hfs_img,
    ])
    pack_udzo_dmg(hfs_img, dmg_path)
    os.remove(hfs_img)
    shutil.rmtree(dmg_stage)

    # 10-pkg-cocoa + pack into Apple .pkg via /usr/bin/pkgbuild
    pkg_app, _, pkg_res = build_clang_app(
        "CorpusPkgApp.app", "CorpusPkgApp", "org.edenos.CorpusPkgApp", "1.0.10",
        "apps/10-pkg-cocoa/main.m", ["Cocoa", "CoreServices"],
        extra_flags=["-fobjc-arc"],
    )
    with open(os.path.join(pkg_res, "corpus-token.txt"), "w", encoding="utf-8") as f:
        f.write("CORPUS_PKG_UNPACK_VERIFIED_10\n")
    pkg_stage = os.path.join(out, "pkg-stage")
    if os.path.exists(pkg_stage):
        shutil.rmtree(pkg_stage)
    os.makedirs(pkg_stage, exist_ok=True)
    shutil.copytree(pkg_app, os.path.join(pkg_stage, "CorpusPkgApp.app"), symlinks=True)
    pkg_path = os.path.join(pkgs_dir, "CorpusPkgApp.pkg")
    run([
        "/usr/bin/pkgbuild",
        "--root", pkg_stage,
        "--identifier", "org.edenos.CorpusPkgApp",
        "--version", "1.0.10",
        "--install-location", "/Applications",
        pkg_path,
    ])
    shutil.rmtree(pkg_stage)

    print(f"CORPUS-BUILD-OK arch={arch} apps=10 dmg={dmg_path} pkg={pkg_path}")


if __name__ == "__main__":
    main()
