#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
build-harmony-theme.py -- Compiles Resources/HarmonyTheme/harmony-tokens.json
into the binary HarmonyTheme.car catalog for EdenOS CoreUI.

Mathematically verifies WCAG AA contrast (>= 4.5:1 for primary & secondary text
pairs and white-on-accent-fill pairs) and asserts defaultBackdropBlur == False.

Stages SystemAppearance.bundle into sysroot-arm64 and/or sysroot-amd64.
"""

from __future__ import annotations

import argparse
import json
import os
import plistlib
import struct
import sys
from pathlib import Path
from typing import Dict, List, Tuple

HTHM_MAGIC = 0x4D485448  # 'HTHM'
HTHM_VERSION = 1

APPEARANCE_IDS = {
    "Light": 0,
    "Dark": 1,
    "HighContrastLight": 2,
    "HighContrastDark": 3,
}

THEME_IDS = {
    "Modern": 0,
    "Classic": 1,
}


def fnv1a64(s: str) -> int:
    h = 0xCBF29CE484222325
    for b in s.encode("utf-8"):
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def parse_hex_rgba(s: str) -> Tuple[float, float, float, float]:
    s = s.strip().lstrip("#")
    if len(s) == 6:
        r = int(s[0:2], 16) / 255.0
        g = int(s[2:4], 16) / 255.0
        b = int(s[4:6], 16) / 255.0
        return (r, g, b, 1.0)
    if len(s) == 8:
        r = int(s[0:2], 16) / 255.0
        g = int(s[2:4], 16) / 255.0
        b = int(s[4:6], 16) / 255.0
        a = int(s[6:8], 16) / 255.0
        return (r, g, b, a)
    raise ValueError(f"Invalid hex color: {s}")


def srgb_to_linear(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def relative_luminance(rgb: Tuple[float, float, float]) -> float:
    return (
        0.2126 * srgb_to_linear(rgb[0])
        + 0.7152 * srgb_to_linear(rgb[1])
        + 0.0722 * srgb_to_linear(rgb[2])
    )


def contrast_ratio(c1: Tuple[float, float, float, float],
                   c2: Tuple[float, float, float, float]) -> float:
    l1 = relative_luminance(c1[:3])
    l2 = relative_luminance(c2[:3])
    hi, lo = (l1, l2) if l1 >= l2 else (l2, l1)
    return (hi + 0.05) / (lo + 0.05)


def verify_tokens(spec: dict) -> None:
    if spec.get("defaultBackdropBlur", True) is not False:
        raise AssertionError("defaultBackdropBlur MUST be false")

    white = (1.0, 1.0, 1.0, 1.0)
    for acc_name, acc in spec["accents"].items():
        for key in ("lightFill", "darkFill", "hcLightFill", "hcDarkFill"):
            rgba = parse_hex_rgba(acc[key])
            cr = contrast_ratio(white, rgba)
            if cr < 4.5:
                raise AssertionError(
                    f"WCAG FAIL: white on accent {acc_name}.{key} contrast={cr:.2f} < 4.5"
                )

    for theme_name, theme in spec["themes"].items():
        if theme["metrics"].get("defaultBackdropBlur", 1.0) != 0.0:
            raise AssertionError(f"{theme_name}.metrics.defaultBackdropBlur != 0.0")
        for app_name, colors in theme["appearances"].items():
            label = parse_hex_rgba(colors["labelColor"])
            sec = parse_hex_rgba(colors["secondaryLabelColor"])
            for bg_key in (
                "windowBackgroundColor",
                "underPageBackgroundColor",
                "controlBackgroundColor",
                "titlebarBackgroundColor",
            ):
                bg = parse_hex_rgba(colors[bg_key])
                cr_pri = contrast_ratio(label, bg)
                cr_sec = contrast_ratio(sec, bg)
                if cr_pri < 4.5:
                    raise AssertionError(
                        f"WCAG FAIL: {theme_name}/{app_name} labelColor vs {bg_key} = {cr_pri:.2f}"
                    )
                if cr_sec < 4.5:
                    raise AssertionError(
                        f"WCAG FAIL: {theme_name}/{app_name} secondaryLabelColor vs {bg_key} = {cr_sec:.2f}"
                    )
            sel_bg = parse_hex_rgba(colors["selectedContentBackgroundColor"])
            cr_sel = contrast_ratio(white, sel_bg)
            if cr_sel < 4.5:
                raise AssertionError(
                    f"WCAG FAIL: {theme_name}/{app_name} white vs selectedContentBackgroundColor = {cr_sel:.2f}"
                )


def compile_hthm(spec: dict) -> bytes:
    str_buf = bytearray()
    str_map: Dict[str, int] = {}

    def intern(s: str) -> int:
        if s in str_map:
            return str_map[s]
        off = len(str_buf)
        str_buf.extend(s.encode("utf-8") + b"\x00")
        str_map[s] = off
        return off

    color_records: List[bytes] = []
    metric_records: List[bytes] = []
    accent_records: List[bytes] = []

    for theme_name, theme in spec["themes"].items():
        fam_id = THEME_IDS[theme_name]
        for app_name, colors in theme["appearances"].items():
            app_id = APPEARANCE_IDS[app_name]
            for cname, chex in sorted(colors.items()):
                r, g, b, a = parse_hex_rgba(chex)
                off = intern(cname)
                h = fnv1a64(cname)
                color_records.append(
                    struct.pack("<BBHIQffff", fam_id, app_id, 0, off, h, r, g, b, a)
                )
        for mname, mval in sorted(theme["metrics"].items()):
            off = intern(mname)
            h = fnv1a64(mname)
            metric_records.append(
                struct.pack("<B3xIQd", fam_id, off, h, float(mval))
            )

    for acc_name, acc in sorted(spec["accents"].items(), key=lambda kv: kv[1]["id"]):
        aid = int(acc["id"])
        off = intern(acc_name)
        fills = [
            parse_hex_rgba(acc["lightFill"]),
            parse_hex_rgba(acc["darkFill"]),
            parse_hex_rgba(acc["hcLightFill"]),
            parse_hex_rgba(acc["hcDarkFill"]),
        ]
        texts = [
            parse_hex_rgba(acc["lightText"]),
            parse_hex_rgba(acc["darkText"]),
            parse_hex_rgba(acc["hcLightText"]),
            parse_hex_rgba(acc["hcDarkText"]),
        ]
        rec = bytearray(struct.pack("<II", aid, off))
        for rgba in fills:
            rec.extend(struct.pack("<ffff", *rgba))
        for rgba in texts:
            rec.extend(struct.pack("<ffff", *rgba))
        accent_records.append(bytes(rec))

    header_size = 32
    colors_blob = b"".join(color_records)
    metrics_blob = b"".join(metric_records)
    accents_blob = b"".join(accent_records)
    str_off = header_size + len(colors_blob) + len(metrics_blob) + len(accents_blob)
    flags = 0  # bit 0 = defaultBackdropBlur = 0 (false)

    header = struct.pack(
        "<IIIIIIII",
        HTHM_MAGIC,
        HTHM_VERSION,
        flags,
        len(color_records),
        len(metric_records),
        len(accent_records),
        str_off,
        len(str_buf),
    )
    return header + colors_blob + metrics_blob + accents_blob + bytes(str_buf)


def stage_bundle(sysroot: Path, car_bytes: bytes) -> None:
    bundle = sysroot / "System/Library/CoreServices/SystemAppearance.bundle"
    res = bundle / "Contents/Resources"
    res.mkdir(parents=True, exist_ok=True)

    info_plist = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleIdentifier": "org.edenos.Harmony",
        "CFBundleName": "SystemAppearance",
        "CFBundlePackageType": "BNDL",
        "CFBundleShortVersionString": "1.0",
        "CFBundleVersion": "1",
        "EdenHarmonyDefaultThemeFamily": "Modern",
        "EdenHarmonyDefaultAccent": "Teal",
        "EdenHarmonyDefaultBackdropBlur": False,
    }
    with open(bundle / "Contents/Info.plist", "wb") as f:
        plistlib.dump(info_plist, f, fmt=plistlib.FMT_XML)

    car_path = res / "HarmonyTheme.car"
    car_path.write_bytes(car_bytes)


def main() -> int:
    ap = argparse.ArgumentParser(description="Compile EdenOS HarmonyTheme.car")
    ap.add_argument("--arch", choices=("arm64", "amd64", "both"), default="both")
    ap.add_argument(
        "--sysroot",
        default=None,
        help="Explicit sysroot directory (overrides ../build/sysroot-<arch>; requires single --arch)",
    )
    ap.add_argument(
        "--tokens",
        default=None,
        help="Path to harmony-tokens.json (default: Resources/HarmonyTheme/harmony-tokens.json)",
    )
    args = ap.parse_args()

    if args.sysroot and args.arch == "both":
        ap.error("--sysroot requires --arch arm64 or --arch amd64")

    root = Path(__file__).resolve().parent.parent
    build = root.parent / "build"
    tokens_path = Path(args.tokens) if args.tokens else (root / "Resources/HarmonyTheme/harmony-tokens.json")

    with open(tokens_path, "r", encoding="utf-8") as f:
        spec = json.load(f)

    verify_tokens(spec)
    car_bytes = compile_hthm(spec)

    arches = ("arm64", "amd64") if args.arch == "both" else (args.arch,)
    for arch in arches:
        sysroot = Path(args.sysroot) if args.sysroot else (build / f"sysroot-{arch}")
        stage_bundle(sysroot, car_bytes)
        print(
            f"HarmonyTheme [{arch}]: staged SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car "
            f"({len(car_bytes)} bytes, WCAG AA verified, defaultBackdropBlur=false)"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
