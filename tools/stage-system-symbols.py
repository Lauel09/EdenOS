#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
stage-system-symbols.py -- Upstream Lucide (ISC) -> EdenOS CoreGlyphs.bundle stager.

Downloads and SHA-256 verifies a pinned upstream Lucide icon release
(lucide-static@1.91.0, ISC license) out-of-tree under:
    /Users/ariya/eden-os/build/third_party/lucide-icons/

Rasterizes 98 canonical Apple SF Symbol names at 5 crisp optical sizes
(16, 24, 32, 48, 64 px) as pure-white (#FFFFFF) premultiplied RGBA
alpha-template PNGs with uniform optical padding and tuned stroke weights,
and stages CoreGlyphs.bundle into sysroot-arm64 and/or sysroot-amd64.

Usage:
    python3 tools/stage-system-symbols.py [--arch arm64|amd64|both] [--force]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import zlib
from pathlib import Path
from typing import Dict, List, Tuple

LUCIDE_PKG = "lucide-static"
LUCIDE_VERSION = "1.91.0"
LUCIDE_TARBALL = f"{LUCIDE_PKG}-{LUCIDE_VERSION}.tgz"
LUCIDE_SHA256 = "98e0b4bf2995f4fcf356442c6dc6e66980c4d5d45f71a2635d01be1a0b327b5d"

OPTICAL_SIZES = (16, 24, 32, 48, 64)

# Optical stroke width normalized to 24x24 Lucide viewBox per pixel bucket.
# Slightly heavier at 16px/24px so 13pt @1x/@2x menu bar symbols stay legible;
# refined at 32px-64px to match macOS SF Symbols Regular/Medium weight.
STROKE_WIDTH_BY_SIZE = {
    16: 2.25,
    24: 2.15,
    32: 2.00,
    48: 1.85,
    64: 1.75,
}

# Optical inset on each side of the 24x24 Lucide canvas:
# 2.2 / (24 + 4.4) = 7.7% outer pad + Lucide's own ~2px inner margin ~= 11-12% total optical inset.
OPTICAL_PAD = 2.2

# Curated mapping: SF Symbol Name -> (lucide_icon, fill_mode, baseline_offset)
# fill_mode:
#   "stroke"        : pure outline stroke (fill="none", stroke="#FFFFFF")
#   "fill"          : solid silhouette (fill="#FFFFFF", stroke="#FFFFFF")
#   "fill_first"    : fill first closed shape (speaker cone, lock body, sun disc) + stroke remainder
#   "knockout_fill" : solid white outer container with anti-aliased transparent knocked-out inner glyph
#   "stroke_bold"   : slightly bolder stroke (+0.30) for intricate .fill icons
SYMBOL_SPECS: Dict[str, Tuple[str, str, float]] = {
    # --- Menu Bar & System Status (20) ---
    "wifi":                      ("wifi",               "stroke",      0.0),
    "wifi.slash":                ("wifi-off",           "stroke",      0.0),
    "wifi.exclamationmark":      ("wifi-high",          "stroke",      0.0),
    "speaker.wave.3.fill":       ("volume-2",           "fill_first",  0.0),
    "speaker.wave.2.fill":       ("volume-1",           "fill_first",  0.0),
    "speaker.wave.1.fill":       ("volume",             "fill_first",  0.0),
    "speaker.slash.fill":        ("volume-x",           "fill_first",  0.0),
    "battery.100":               ("battery-full",       "stroke",      0.0),
    "battery.50":                ("battery-medium",     "stroke",      0.0),
    "battery.25":                ("battery-low",        "stroke",      0.0),
    "battery.100.bolt":          ("battery-charging",   "stroke",      0.0),
    "clock":                     ("clock",              "stroke",      0.0),
    "moon.fill":                 ("moon",               "fill",        0.0),
    "sun.max.fill":              ("sun",                "fill_first",  0.0),
    "magnifyingglass":           ("search",             "stroke",      0.0),
    "command":                   ("command",            "stroke",      0.0),
    "apple.logo":                ("leaf",               "fill",        0.0),
    "bell":                      ("bell",               "stroke",      0.0),
    "bell.slash":                ("bell-off",           "stroke",      0.0),
    "bluetooth":                 ("bluetooth",          "stroke",      0.0),

    # --- System Settings Sidebar & Panes (22) ---
    "gearshape":                 ("settings",           "stroke",      0.0),
    "gearshape.fill":            ("settings",           "knockout_fill", 0.0),
    "info.circle":               ("info",               "stroke",      0.0),
    "paintbrush":                ("paintbrush",         "stroke",      0.0),
    "display":                   ("monitor",            "stroke",      0.0),
    "desktopcomputer":           ("laptop",             "stroke",      0.0),
    "network":                   ("network",            "stroke",      0.0),
    "globe":                     ("globe",              "stroke",      0.0),
    "keyboard":                  ("keyboard",           "stroke",      0.0),
    "computermouse":             ("mouse",              "stroke",      0.0),
    "hand.point.up.left":        ("pointer",            "stroke",      0.0),
    "person.circle":             ("circle-user-round",  "stroke",      0.0),
    "person.2":                  ("users",              "stroke",      0.0),
    "lock":                      ("lock",               "stroke",      0.0),
    "lock.fill":                 ("lock",               "fill_first",  0.0),
    "lock.open":                 ("lock-open",          "stroke",      0.0),
    "key.fill":                  ("key-round",          "stroke_bold", 0.0),
    "shield":                    ("shield",             "stroke",      0.0),
    "shield.fill":               ("shield",             "fill",        0.0),
    "power":                     ("power",              "stroke",      0.0),
    "arrow.clockwise":           ("rotate-cw",          "stroke",      0.0),
    "zzz":                       ("moon-star",          "stroke",      0.0),

    # --- Window Chrome, Navigation & Controls (21) ---
    "xmark":                     ("x",                  "stroke",      0.0),
    "xmark.circle.fill":         ("circle-x",           "knockout_fill", 0.0),
    "minus":                     ("minus",              "stroke",        0.0),
    "plus":                      ("plus",               "stroke",        0.0),
    "plus.circle":               ("circle-plus",        "stroke",        0.0),
    "checkmark":                 ("check",              "stroke",        0.0),
    "checkmark.circle.fill":     ("circle-check",       "knockout_fill", 0.0),
    "chevron.left":              ("chevron-left",       "stroke",      0.0),
    "chevron.right":             ("chevron-right",      "stroke",      0.0),
    "chevron.up":                ("chevron-up",         "stroke",      0.0),
    "chevron.down":              ("chevron-down",       "stroke",      0.0),
    "arrow.left":                ("arrow-left",         "stroke",      0.0),
    "arrow.right":               ("arrow-right",        "stroke",      0.0),
    "arrow.up":                  ("arrow-up",           "stroke",      0.0),
    "arrow.down":                ("arrow-down",         "stroke",      0.0),
    "sidebar.left":              ("panel-left",         "stroke",      0.0),
    "ellipsis":                  ("ellipsis",           "stroke",      0.0),
    "ellipsis.circle":           ("circle-ellipsis",    "stroke",      0.0),
    "slider.horizontal.3":       ("sliders-horizontal", "stroke",      0.0),
    "square.grid.2x2":           ("layout-grid",        "stroke",      0.0),
    "list.bullet":               ("list",               "stroke",      0.0),

    # --- Files, Dock, Finder, Installer & Apps (25) ---
    "folder":                    ("folder",             "stroke",      0.0),
    "folder.fill":               ("folder",             "fill",        0.0),
    "doc":                       ("file",               "stroke",      0.0),
    "doc.text":                  ("file-text",          "stroke",      0.0),
    "doc.zipper":                ("file-archive",       "stroke",      0.0),
    "externaldrive":             ("hard-drive",         "stroke",      0.0),
    "opticaldiscdrive":          ("disc",               "stroke",      0.0),
    "arrow.down.circle":         ("circle-arrow-down",  "stroke",      0.0),
    "arrow.down.circle.fill":    ("circle-arrow-down",  "knockout_fill", 0.0),
    "tray.and.arrow.down":       ("inbox",              "stroke",      0.0),
    "trash":                     ("trash-2",            "stroke",      0.0),
    "trash.fill":                ("trash-2",            "stroke_bold", 0.0),
    "terminal":                  ("terminal",           "stroke",      0.0),
    "hammer":                    ("hammer",             "stroke",      0.0),
    "wrench.and.screwdriver":    ("wrench",             "stroke",      0.0),
    "safari":                    ("compass",            "stroke",      0.0),
    "app.badge":                 ("app-window-mac",     "stroke",      0.0),
    "shippingbox":               ("package",            "stroke",      0.0),
    "shippingbox.fill":          ("package",            "stroke_bold", 0.0),
    "square.and.arrow.up":       ("share",              "stroke",      0.0),
    "square.and.arrow.down":     ("download",           "stroke",      0.0),
    "doc.on.doc":                ("copy",               "stroke",      0.0),
    "scissors":                  ("scissors",           "stroke",      0.0),
    "clipboard":                 ("clipboard",          "stroke",      0.0),
    "house":                     ("house",              "stroke",      0.0),

    # --- Media & Alerts (15) ---
    "play.fill":                 ("play",               "fill",        0.0),
    "pause.fill":                ("pause",              "fill",        0.0),
    "stop.fill":                 ("square",             "fill",        0.0),
    "backward.fill":             ("rewind",             "fill",        0.0),
    "forward.fill":              ("fast-forward",       "fill",        0.0),
    "exclamationmark.triangle":      ("triangle-alert", "stroke",      0.0),
    "exclamationmark.triangle.fill": ("triangle-alert", "knockout_fill", 0.0),
    "exclamationmark.circle":    ("circle-alert",       "stroke",      0.0),
    "questionmark.circle":       ("circle-help",        "stroke",      0.0),
    "star":                      ("star",               "stroke",      0.0),
    "star.fill":                 ("star",               "fill",        0.0),
    "heart":                     ("heart",              "stroke",      0.0),
    "heart.fill":                ("heart",              "fill",        0.0),
    "eye":                       ("eye",                "stroke",      0.0),
    "eye.slash":                 ("eye-off",            "stroke",      0.0),
}

# Helpful SF Symbol aliases (e.g. legacy or alternate names -> canonical SF Symbol name)
SYMBOL_ALIASES: Dict[str, str] = {
    "gear":                       "gearshape",
    "gear.fill":                  "gearshape.fill",
    "magnifyingglass.circle":     "magnifyingglass",
    "speaker.fill":               "speaker.wave.1.fill",
    "speaker.3.fill":             "speaker.wave.3.fill",
    "speaker.2.fill":             "speaker.wave.2.fill",
    "speaker.1.fill":             "speaker.wave.1.fill",
    "battery.100percent":         "battery.100",
    "person.crop.circle":         "person.circle",
    "house.fill":                 "house",
    "xmark.circle":               "xmark.circle.fill",
    "checkmark.circle":           "checkmark.circle.fill",
    "wrench":                     "wrench.and.screwdriver",
    "doc.plaintext":              "doc.text",
    "folder.badge.plus":          "folder",
    "sun.max":                    "sun.max.fill",
    "moon":                       "moon.fill",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def ensure_lucide_extracted(cache_dir: Path) -> Tuple[Path, Path]:
    """Ensure pinned Lucide tarball is present, SHA-256 verified, and extracted."""
    cache_dir.mkdir(parents=True, exist_ok=True)
    tarball = cache_dir / LUCIDE_TARBALL
    extracted = cache_dir / f"{LUCIDE_PKG}-{LUCIDE_VERSION}"
    icons_dir = extracted / "package" / "icons"
    license_file = extracted / "package" / "LICENSE"

    if not tarball.exists():
        npm = shutil.which("npm") or "/opt/homebrew/bin/npm"
        if not os.path.exists(npm):
            raise RuntimeError("npm not found; cannot download pinned lucide-static tarball")
        print(f"Downloading {LUCIDE_PKG}@{LUCIDE_VERSION} into {cache_dir}...")
        subprocess.run(
            [npm, "pack", f"{LUCIDE_PKG}@{LUCIDE_VERSION}"],
            cwd=str(cache_dir),
            check=True,
        )

    got_sha = sha256_file(tarball)
    if got_sha != LUCIDE_SHA256:
        raise RuntimeError(
            f"SHA-256 mismatch for {tarball}: got {got_sha}, expected {LUCIDE_SHA256}"
        )

    if not icons_dir.is_dir() or not license_file.is_file():
        extracted.mkdir(parents=True, exist_ok=True)
        with tarfile.open(tarball, "r:gz") as tf:
            tf.extractall(path=extracted)

    return icons_dir, license_file


def make_asset_id(lucide_icon: str, fill_mode: str) -> str:
    if fill_mode == "stroke":
        return lucide_icon
    return f"{lucide_icon}--{fill_mode}"


def transform_svg(svg_text: str, fill_mode: str, stroke_width: float) -> str:
    """Normalize Lucide SVG for crisp pure-white template rasterization."""
    sw = stroke_width
    if fill_mode == "stroke_bold":
        sw = round(stroke_width + 0.30, 2)
    elif fill_mode == "fill":
        sw = round(max(1.4, stroke_width - 0.15), 2)

    vb_min = -OPTICAL_PAD
    vb_span = 24.0 + 2.0 * OPTICAL_PAD
    out = re.sub(
        r'viewBox="0 0 24 24"',
        f'viewBox="{vb_min:.2f} {vb_min:.2f} {vb_span:.2f} {vb_span:.2f}"',
        svg_text,
    )
    out = re.sub(r'stroke="currentColor"', 'stroke="#FFFFFF"', out)
    out = re.sub(r'stroke-width="[^"]*"', f'stroke-width="{sw:.2f}"', out)

    if fill_mode == "fill":
        out = re.sub(r'fill="none"', 'fill="#FFFFFF"', out, count=1)
    elif fill_mode == "fill_first":
        # Fill the primary closed body element (<rect>, <circle>, or first <path>)
        # while keeping secondary waves/shackles/rays stroked.
        def _add_fill(m: re.Match) -> str:
            tag = m.group(0)
            if 'fill=' in tag:
                return tag
            return tag[:-2] + ' fill="#FFFFFF" />'

        if re.search(r'<rect\b[^>]*/>', out):
            out = re.sub(r'<rect\b[^>]*/>', _add_fill, out, count=1)
        elif re.search(r'<circle\b[^>]*/>', out):
            out = re.sub(r'<circle\b[^>]*/>', _add_fill, out, count=1)
        else:
            out = re.sub(r'<path\b[^>]*/>', _add_fill, out, count=1)
    elif fill_mode == "knockout_fill":
        # Fill the first container shape solid #FFFFFF and paint all subsequent inner
        # shapes/strokes in #000000 so premultiply_white_png(knockout=True) punches
        # crisp anti-aliased transparent cutouts matching Apple SF Symbols .fill glyphs.
        ko_sw = round(max(2.15, stroke_width + 0.25), 2)
        elem_pat = re.compile(r'<(circle|path|rect|line|polyline|polygon)\b[^>]*/>')
        idx = [0]

        def _knockout_elem(m: re.Match) -> str:
            tag = m.group(0)
            kind = m.group(1)
            i = idx[0]
            idx[0] += 1
            if i == 0:
                return tag[:-2] + ' fill="#FFFFFF" stroke="#FFFFFF" />'
            if kind == "circle":
                return tag[:-2] + ' fill="#000000" stroke="#000000" />'
            return tag[:-2] + f' fill="none" stroke="#000000" stroke-width="{ko_sw:.2f}" />'

        out = elem_pat.sub(_knockout_elem, out)

    return out


def premultiply_white_png(png_path: Path, knockout: bool = False) -> None:
    """Normalize RGBA PNG to pure-white (#FFFFFF) premultiplied alpha (R=G=B=A)."""
    data = png_path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise RuntimeError(f"Not a valid PNG: {png_path}")

    pos = 8
    width = height = 0
    bit_depth = color_type = 0
    idat_parts: List[bytes] = []
    while pos + 8 <= len(data):
        length, ctype = struct.unpack(">I4s", data[pos:pos + 8])
        cdata = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit_depth, color_type, _, _, _ = struct.unpack(">IIBBBBB", cdata)
        elif ctype == b"IDAT":
            idat_parts.append(cdata)
        elif ctype == b"IEND":
            break

    if bit_depth != 8 or color_type != 6:
        raise RuntimeError(f"Expected 8-bit RGBA PNG, got depth={bit_depth} type={color_type}")

    raw = zlib.decompress(b"".join(idat_parts))
    stride = width * 4
    prev = bytearray(stride)
    out_raw = bytearray()

    def paeth(a: int, b: int, c: int) -> int:
        p = a + b - c
        pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
        if pa <= pb and pa <= pc:
            return a
        return b if pb <= pc else c

    in_pos = 0
    for _ in range(height):
        ftype = raw[in_pos]
        in_pos += 1
        row = bytearray(raw[in_pos:in_pos + stride])
        in_pos += stride
        if ftype == 1:  # Sub
            for i in range(4, stride):
                row[i] = (row[i] + row[i - 4]) & 0xFF
        elif ftype == 2:  # Up
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:  # Average
            for i in range(stride):
                left = row[i - 4] if i >= 4 else 0
                row[i] = (row[i] + ((left + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:  # Paeth
            for i in range(stride):
                left = row[i - 4] if i >= 4 else 0
                up = prev[i]
                ul = prev[i - 4] if i >= 4 else 0
                row[i] = (row[i] + paeth(left, up, ul)) & 0xFF
        prev = row

        # Emit filter=0 row with pure-white premultiplied RGBA (R=G=B=A, Alpha=A).
        # In knockout mode, black inner strokes modulate alpha to 0 with smooth AA edges.
        out_raw.append(0)
        if knockout:
            for x in range(0, stride, 4):
                r = row[x]
                a = (row[x + 3] * r + 127) // 255
                out_raw.extend((a, a, a, a))
        else:
            for x in range(0, stride, 4):
                a = row[x + 3]
                out_raw.extend((a, a, a, a))

    def make_chunk(tag: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(
            ">I", zlib.crc32(tag + payload) & 0xFFFFFFFF
        )

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(out_raw), 9)
    png_bytes = (
        b"\x89PNG\r\n\x1a\n"
        + make_chunk(b"IHDR", ihdr)
        + make_chunk(b"IDAT", idat)
        + make_chunk(b"IEND", b"")
    )
    png_path.write_bytes(png_bytes)


def find_magick() -> str:
    for candidate in ("/opt/homebrew/bin/magick", shutil.which("magick")):
        if candidate and os.path.exists(candidate):
            return candidate
    raise RuntimeError("ImageMagick 'magick' binary not found")


def rasterize_one(
    magick_bin: str,
    svg_path: Path,
    asset_id: str,
    fill_mode: str,
    out_root: Path,
    tmp_dir: Path,
) -> Tuple[str, int]:
    svg_text = svg_path.read_text(encoding="utf-8")
    count = 0
    for sz in OPTICAL_SIZES:
        sw = STROKE_WIDTH_BY_SIZE[sz]
        mod_svg = transform_svg(svg_text, fill_mode, sw)
        tmp_svg = tmp_dir / f"{asset_id}-{sz}.svg"
        tmp_svg.write_text(mod_svg, encoding="utf-8")
        out_png = out_root / str(sz) / f"{asset_id}.png"
        out_png.parent.mkdir(parents=True, exist_ok=True)

        # Render at 4x supersampled density then Lanczos-filter down to exact sz x sz
        # for smooth, alias-free Retina strokes.
        density = max(288, sz * 12)
        subprocess.run(
            [
                magick_bin,
                "-background", "none",
                "-density", str(density),
                f"MSVG:{tmp_svg}",
                "-filter", "Lanczos",
                "-resize", f"{sz}x{sz}!",
                "-depth", "8",
                f"PNG32:{out_png}",
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        premultiply_white_png(out_png, knockout=(fill_mode == "knockout_fill"))
        tmp_svg.unlink(missing_ok=True)
        count += 1
    return asset_id, count


def compute_config_hash() -> str:
    h = hashlib.sha256()
    h.update(f"{LUCIDE_PKG}:{LUCIDE_VERSION}:{LUCIDE_SHA256}\n".encode())
    h.update(f"pad={OPTICAL_PAD};strokes={sorted(STROKE_WIDTH_BY_SIZE.items())}\n".encode())
    for k in sorted(SYMBOL_SPECS):
        h.update(f"{k}={SYMBOL_SPECS[k]}\n".encode())
    return h.hexdigest()[:16]


def build_raster_cache(
    icons_dir: Path, cache_dir: Path, force: bool = False
) -> Path:
    cfg_hash = compute_config_hash()
    raster_dir = cache_dir / f"raster-cache-{cfg_hash}"
    stamp = raster_dir / ".complete"

    if stamp.exists() and not force:
        return raster_dir

    if raster_dir.exists():
        shutil.rmtree(raster_dir)
    raster_dir.mkdir(parents=True, exist_ok=True)

    # Deduplicate (lucide_icon, fill_mode) pairs
    unique_assets: Dict[str, Tuple[str, str]] = {}
    for sf_name, (lucide_icon, fill_mode, _) in SYMBOL_SPECS.items():
        aid = make_asset_id(lucide_icon, fill_mode)
        svg_path = icons_dir / f"{lucide_icon}.svg"
        if not svg_path.is_file():
            raise FileNotFoundError(f"Lucide SVG not found for {sf_name}: {svg_path}")
        unique_assets[aid] = (lucide_icon, fill_mode)

    magick_bin = find_magick()
    print(
        f"Rasterizing {len(unique_assets)} unique Lucide assets x {len(OPTICAL_SIZES)} optical sizes "
        f"({len(unique_assets) * len(OPTICAL_SIZES)} PNGs)..."
    )

    with tempfile.TemporaryDirectory(prefix="eden-symbols-svg-") as td:
        tmp_dir = Path(td)
        total_pngs = 0
        workers = min(8, os.cpu_count() or 4)
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
            futs = [
                ex.submit(
                    rasterize_one,
                    magick_bin,
                    icons_dir / f"{lucide_icon}.svg",
                    aid,
                    fill_mode,
                    raster_dir,
                    tmp_dir,
                )
                for aid, (lucide_icon, fill_mode) in sorted(unique_assets.items())
            ]
            for fut in concurrent.futures.as_completed(futs):
                _, n = fut.result()
                total_pngs += n

    stamp.write_text(f"ok assets={len(unique_assets)} pngs={total_pngs}\n", encoding="utf-8")
    print(f"Raster cache ready: {total_pngs} PNGs in {raster_dir}")
    return raster_dir


def stage_bundle(sysroot: Path, raster_dir: Path, license_file: Path) -> None:
    bundle = sysroot / "System" / "Library" / "CoreServices" / "CoreGlyphs.bundle"
    contents = bundle / "Contents"
    resources = contents / "Resources"
    glyphs_dst = resources / "glyphs"

    if bundle.exists():
        shutil.rmtree(bundle)
    resources.mkdir(parents=True, exist_ok=True)

    # 1. Contents/Info.plist
    info_plist = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleIdentifier": "com.apple.CoreGlyphs",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": "CoreGlyphs",
        "CFBundlePackageType": "BNDL",
        "CFBundleShortVersionString": "1.0",
        "CFBundleVersion": "100",
        "EdenSymbolPackSource": f"{LUCIDE_PKG}@{LUCIDE_VERSION}",
        "EdenSymbolPackLicense": "ISC",
        "EdenSymbolCount": len(SYMBOL_SPECS),
        "EdenAliasCount": len(SYMBOL_ALIASES),
    }
    with open(contents / "Info.plist", "wb") as f:
        plistlib.dump(info_plist, f, fmt=plistlib.FMT_XML, sort_keys=True)

    # 2. Contents/Resources/SymbolMap.plist
    symbols_dict = {}
    for sf_name, (lucide_icon, fill_mode, baseline) in sorted(SYMBOL_SPECS.items()):
        symbols_dict[sf_name] = {
            "AssetID": make_asset_id(lucide_icon, fill_mode),
            "LucideIcon": lucide_icon,
            "FillMode": fill_mode,
            "BaselineOffset": float(baseline),
            "OpticalScale": 1.0,
        }

    symbol_map = {
        "FormatVersion": 1,
        "Source": f"{LUCIDE_PKG}@{LUCIDE_VERSION}",
        "License": "ISC",
        "OpticalSizes": list(OPTICAL_SIZES),
        "Symbols": symbols_dict,
        "Aliases": dict(sorted(SYMBOL_ALIASES.items())),
    }
    with open(resources / "SymbolMap.plist", "wb") as f:
        plistlib.dump(symbol_map, f, fmt=plistlib.FMT_XML, sort_keys=True)

    # 3. License attribution
    shutil.copy2(license_file, resources / "LICENSE-LUCIDE.txt")

    # 4. Copy optical size PNG directories
    for sz in OPTICAL_SIZES:
        src_sz = raster_dir / str(sz)
        dst_sz = glyphs_dst / str(sz)
        shutil.copytree(src_sz, dst_sz)

    png_count = sum(1 for _ in glyphs_dst.rglob("*.png"))
    print(
        f"Staged {bundle}: {len(SYMBOL_SPECS)} canonical symbols "
        f"(+{len(SYMBOL_ALIASES)} aliases), {png_count} PNG glyphs"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description="Stage EdenOS CoreGlyphs.bundle from upstream Lucide")
    parser.add_argument("--arch", choices=("arm64", "amd64", "both"), default="both")
    parser.add_argument("--force", action="store_true", help="Force re-rasterization of all PNG glyphs")
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    repo_root = script_dir.parent
    build_root = (repo_root.parent / "build").resolve()
    cache_dir = build_root / "third_party" / "lucide-icons"

    icons_dir, license_file = ensure_lucide_extracted(cache_dir)
    raster_dir = build_raster_cache(icons_dir, cache_dir, force=args.force)

    arches = ("arm64", "amd64") if args.arch == "both" else (args.arch,)
    for arch in arches:
        sysroot = build_root / f"sysroot-{arch}"
        if not sysroot.is_dir():
            raise FileNotFoundError(f"Sysroot not found: {sysroot}")
        stage_bundle(sysroot, raster_dir, license_file)

    return 0


if __name__ == "__main__":
    sys.exit(main())
