#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
HB-L5-storyboard-gate-mkbundle.py -- Build a stock-SDK macOS Cocoa .app bundle
containing:
  - Contents/Info.plist (NSMainStoryboardFile = Main, GateColorName, GateImageName)
  - Contents/MacOS/HB-L5-StoryboardGate (provided Mach-O binary)
  - Contents/Resources/Assets.car (authentic macOS CAR with named color + bitmap image)
  - Contents/Resources/Main.storyboardc/
      - Info.plist
      - MainMenu.nib (authentic NIBArchive)
      - WindowController-main.nib (authentic Apple NIBArchive storyboard scene)
"""

import json
import os
import plistlib
import shutil
import struct
import subprocess
import sys


def put_vint32(v: int) -> bytes:
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v == 0:
            b |= 0x80
            out.append(b)
            break
        out.append(b)
    return bytes(out)


class NibArchiveWriter:
    """Clean-room Apple NIBArchive (version 1, coder 9) binary serializer."""

    def __init__(self):
        self.classes = []          # list of (name_str, [fallback_idx, ...])
        self.class_map = {}
        self.keys = []             # list of key_str
        self.key_map = {}
        self.objects = []          # list of [class_idx, [(key_idx, type_code, payload_bytes), ...]]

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

    def put_nil(self, oidx: int, key: str):
        kidx = self.add_key(key)
        self.objects[oidx][1].append((kidx, 9, b""))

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
            key_buf += put_vint32(len(kb))
            key_buf += kb

        cls_buf = bytearray()
        for name, fallbacks in self.classes:
            nb = name.encode("utf-8") + b"\x00"
            cls_buf += put_vint32(len(nb))
            cls_buf += put_vint32(len(fallbacks))
            for fb in fallbacks:
                cls_buf += struct.pack("<I", fb)
            cls_buf += nb

        header_len = 10 + 10 * 4  # 50 bytes
        objects_off = header_len
        keys_off = objects_off + len(obj_buf)
        values_off = keys_off + len(key_buf)
        classes_off = values_off + len(val_buf)

        header = b"NIBArchive" + struct.pack(
            "<10I",
            1,                   # format version
            9,                   # coder version
            len(self.objects),
            objects_off,
            len(self.keys),
            keys_off,
            val_cursor,
            values_off,
            len(self.classes),
            classes_off,
        )
        return header + bytes(obj_buf) + bytes(key_buf) + bytes(val_buf) + bytes(cls_buf)


def build_window_controller_nib() -> bytes:
    """
    Build WindowController-main.nib (authentic Apple macOS NIBArchive scene):
      [0] NSObject { IB.objectdata: #1(NSIBObjectData) }
      [1] NSIBObjectData { NSRoot: #2(NSCustomObject), NSConnections, NSObjectsKeys/Values, ... }
      - File's Owner (#2) -> outlet 'sceneController' -> NSWindowController
      - NSWindowController:
          IBWindowTemplate = NSWindowTemplate (520x360 at 180,180)
          IBWindowTemplateContentViewController = NSClassSwapper(GateViewController / NSViewController)
      - Outlet connectors:
          owner.sceneController -> wc
          wc.window -> win
          wc.storyboard -> placeholder (optional on macOS)
    """
    w = NibArchiveWriter()
    root_wrapper = w.add_object("NSObject")
    ib = w.add_object("NSIBObjectData")
    w.put_ref(root_wrapper, "IB.objectdata", ib)
    w.put_int(root_wrapper, "IB.systemFontUpdateVersion", 1)

    owner = w.add_object("NSCustomObject")
    w.put_ref(owner, "NSClassName", w.add_string("NSObject"))

    wc = w.add_object("NSWindowController")

    win = w.add_object("NSWindowTemplate")
    w.put_ref(win, "NSWindowTitle", w.add_string("HB-L5 Storyboard Gate"))
    w.put_ref(win, "NSWindowClass", w.add_string("NSWindow"))
    w.put_int(win, "NSWindowStyleMask", 15)  # titled|closable|miniaturizable|resizable
    w.put_int(win, "NSWindowBacking", 2)     # buffered
    w.put_ref(win, "NSWindowRect", w.add_string("{{180, 180}, {520, 360}}"))
    w.put_ref(win, "NSScreenRect", w.add_string("{{0, 0}, {1280, 800}}"))
    w.put_ref(win, "NSMinSize", w.add_string("{200, 200}"))
    w.put_ref(win, "NSMaxSize", w.add_string("{10000000000000, 10000000000000}"))
    w.put_int(win, "NSWTFlags", 0)

    content_view = w.add_object("NSView")
    w.put_ref(content_view, "NSFrame", w.add_string("{{0, 0}, {520, 360}}"))
    w.put_ref(win, "NSWindowView", content_view)

    vc = w.add_object("NSClassSwapper")
    w.put_ref(vc, "NSClassName", w.add_string("GateViewController"))
    w.put_ref(vc, "NSOriginalClassName", w.add_string("NSViewController"))
    w.put_int(vc, "showSeguePresentationStyle", 0)

    w.put_ref(wc, "IBWindowTemplate", win)
    w.put_ref(wc, "NSWindow", win)
    w.put_ref(wc, "IBWindowTemplateContentViewController", vc)
    w.put_int(wc, "showSeguePresentationStyle", 0)

    # Outlet: File's Owner.sceneController -> wc (how Apple NSStoryboard finds the controller!)
    conn_scene = w.add_object("NSNibOutletConnector")
    w.put_ref(conn_scene, "NSLabel", w.add_string("sceneController"))
    w.put_ref(conn_scene, "NSSource", owner)
    w.put_ref(conn_scene, "NSDestination", wc)

    # Outlet: wc.window -> win
    conn_win = w.add_object("NSNibOutletConnector")
    w.put_ref(conn_win, "NSLabel", w.add_string("window"))
    w.put_ref(conn_win, "NSSource", wc)
    w.put_ref(conn_win, "NSDestination", win)

    # Outlet: wc.contentViewController -> vc
    conn_cvc = w.add_object("NSNibOutletConnector")
    w.put_ref(conn_cvc, "NSLabel", w.add_string("contentViewController"))
    w.put_ref(conn_cvc, "NSSource", wc)
    w.put_ref(conn_cvc, "NSDestination", vc)

    w.put_ref(ib, "NSRoot", owner)
    w.put_ref(ib, "NSVisibleWindows", w.add_set([], mutable=True))
    w.put_ref(ib, "NSConnections", w.add_array([conn_scene, conn_win, conn_cvc], mutable=True))
    w.put_ref(ib, "NSObjectsKeys", w.add_array([owner, wc, win, content_view, vc]))
    w.put_ref(ib, "NSObjectsValues", w.add_array([owner, owner, owner, win, owner]))
    w.put_ref(ib, "NSOidsKeys", w.add_array([]))
    w.put_ref(ib, "NSOidsValues", w.add_array([]))
    w.put_int(ib, "NSNextOid", 10)
    return w.finish()


def pick_host_assets_car():
    candidates = [
        "/System/Library/ExtensionKit/Extensions/Appearance.appex/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/ControlCenter.app/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/Spotlight.app/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car",
    ]
    for p in candidates:
        if not os.path.exists(p):
            continue
        try:
            data = json.loads(subprocess.check_output(["assetutil", "-I", p], stderr=subprocess.DEVNULL))
        except Exception:
            continue
        colors = [
            x for x in data
            if x.get("AssetType") == "Color"
            and "Name" in x
            and len(x.get("Color components", [])) == 4
        ]
        imgs = [
            x for x in data
            if x.get("AssetType") == "Image"
            and x.get("PixelWidth", 0) > 0
            and x.get("Encoding") in ("ARGB", "Gray")
            and "Name" in x
        ]
        if colors and imgs:
            return p, colors[0]["Name"], imgs[0]["Name"]
    raise RuntimeError("No host Assets.car with named Color + bitmap Image found")


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(f"usage: {sys.argv[0]} <binary_path> <out_app_dir>\n")
        sys.exit(2)

    bin_path, app_dir = sys.argv[1], sys.argv[2]
    macos_dir = os.path.join(app_dir, "Contents", "MacOS")
    res_dir = os.path.join(app_dir, "Contents", "Resources")
    sb_dir = os.path.join(res_dir, "Main.storyboardc")

    if os.path.exists(app_dir):
        shutil.rmtree(app_dir)
    os.makedirs(macos_dir, exist_ok=True)
    os.makedirs(sb_dir, exist_ok=True)

    exe_name = "HB-L5-StoryboardGate"
    shutil.copy2(bin_path, os.path.join(macos_dir, exe_name))
    os.chmod(os.path.join(macos_dir, exe_name), 0o755)

    car_src, color_name, img_name = pick_host_assets_car()
    shutil.copyfile(car_src, os.path.join(res_dir, "Assets.car"))

    # Copy real macOS MainMenu.nib if present, else write a minimal NIBArchive
    host_main_menu = "/System/Library/CoreServices/Diagnostics Reporter.app/Contents/Resources/Main.storyboardc/MainMenu.nib"
    if os.path.exists(host_main_menu):
        shutil.copyfile(host_main_menu, os.path.join(sb_dir, "MainMenu.nib"))
    else:
        w = NibArchiveWriter()
        rw = w.add_object("NSObject")
        ib = w.add_object("NSIBObjectData")
        w.put_ref(rw, "IB.objectdata", ib)
        owner = w.add_object("NSCustomObject")
        w.put_ref(owner, "NSClassName", w.add_string("NSApplication"))
        w.put_ref(ib, "NSRoot", owner)
        w.put_ref(ib, "NSObjectsKeys", w.add_array([owner]))
        w.put_ref(ib, "NSObjectsValues", w.add_array([owner]))
        with open(os.path.join(sb_dir, "MainMenu.nib"), "wb") as f:
            f.write(w.finish())

    with open(os.path.join(sb_dir, "WindowController-main.nib"), "wb") as f:
        f.write(build_window_controller_nib())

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

    app_info = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleExecutable": exe_name,
        "CFBundleIdentifier": "org.edenos.HB-L5-StoryboardGate",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": "HB-L5-StoryboardGate",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": "1.0",
        "CFBundleVersion": "1",
        "LSMinimumSystemVersion": "11.0",
        "NSMainStoryboardFile": "Main",
        "NSPrincipalClass": "NSApplication",
        "GateColorName": color_name,
        "GateImageName": img_name,
    }
    with open(os.path.join(app_dir, "Contents", "Info.plist"), "wb") as f:
        plistlib.dump(app_info, f, fmt=plistlib.FMT_XML)

    print(f"BUILT_BUNDLE app={app_dir} color={color_name} image={img_name}")


if __name__ == "__main__":
    main()
