#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
build-harmony-theme.py -- Compiles per-theme JSON files in Resources/HarmonyTheme/
into the binary HTHM v2 HarmonyTheme.car catalog for EdenOS CoreUI, and can emit
the build-time C fallback header generated directly from modern.json.

Mathematically verifies WCAG AA contrast (>= 4.5:1 for primary & secondary text
pairs and white-on-accent-fill pairs) and validates required keys and styles.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Dict, List, Tuple

HTHM_MAGIC = 0x4D485448  # 'HTHM'
HTHM_VERSION = 2

APPEARANCE_IDS = {
    "Light": 0,
    "Dark": 1,
    "HighContrastLight": 2,
    "HighContrastDark": 3,
}

MATERIAL_IDS = {
    "titlebar": 1,
    "menu": 2,
    "popover": 3,
    "sidebar": 4,
    "hudWindow": 5,
    "dock": 6,
    "fullscreenUI": 7,
    "menuBar": 8,
}

KNOWN_STYLE_VALUES = {
    "dock.shape": {"pill", "shelf"},
    "dock.indicator": {"dot", "glow"},
    "dock.reflection": {"none", "shelf"},
    "dock.separator": {"hairline", "shelf"},
    "dock.tooltip": {"pill", "classic"},
    "dock.badge": {"pill", "classic"},
    "menu.style": {"modern", "classic"},
    "menuBar.style": {"modern", "classic"},
    "popover.style": {"modern", "classic"},
    "button.style": {"modern", "classic"},
    "tooltip.style": {"modern", "classic"},
    "window.style": {"modern", "classic"},
    "window.controls": {"flat", "glossy"},
    "loginScreen.style": {"modern", "classic"},
}

REQUIRED_COLOR_TOKENS = (
    "windowBackgroundColor",
    "underPageBackgroundColor",
    "controlBackgroundColor",
    "titlebarBackgroundColor",
    "titlebarBottomColor",
    "windowTitlebarTopFocused",
    "windowTitlebarBottomFocused",
    "windowTitlebarTopUnfocused",
    "windowTitlebarBottomUnfocused",
    "menuBackgroundColor",
    "labelColor",
    "secondaryLabelColor",
    "tertiaryLabelColor",
    "separatorColor",
    "controlAccentColor",
    "selectedContentBackgroundColor",
    "unemphasizedSelectedContentBackgroundColor",
    "keyboardFocusIndicatorColor",
    "systemRedColor",
    "systemOrangeColor",
    "systemGreenColor",
    "systemBlueColor",
)

REQUIRED_METRICS = (
    "windowCornerRadius",
    "controlCornerRadius",
    "cardCornerRadius",
    "menuCornerRadius",
    "menuSurfaceCornerRadius",
    "popoverCornerRadius",
    "dockCornerRadius",
    "tooltipCornerRadius",
    "dockTooltipCornerRadius",
    "stackCornerRadius",
    "titlebarHeight",
    "menuBarHeight",
    "spacingUnit",
    "cardInset",
    "borderWidth",
    "bevelStrength",
    "ambientShadowRadius",
    "contactShadowRadius",
    "titlebarFontSize",
    "bodyFontSize",
    "captionFontSize",
)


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


def contrast_ratio(
    c1: Tuple[float, float, float, float],
    c2: Tuple[float, float, float, float],
) -> float:
    l1 = relative_luminance(c1[:3])
    l2 = relative_luminance(c2[:3])
    hi, lo = (l1, l2) if l1 >= l2 else (l2, l1)
    return (hi + 0.05) / (lo + 0.05)


def load_theme_dir(themes_dir: Path) -> Tuple[dict, List[dict]]:
    accents_path = themes_dir / "accents.json"
    if not accents_path.is_file():
        raise FileNotFoundError(f"Missing accents.json in {themes_dir}")
    with open(accents_path, "r", encoding="utf-8") as f:
        accents_spec = json.load(f)

    themes: List[dict] = []
    for p in sorted(themes_dir.glob("*.json")):
        if p.name == "accents.json":
            continue
        with open(p, "r", encoding="utf-8") as f:
            t = json.load(f)
        t["_source"] = str(p)
        themes.append(t)

    # Stable order: modern first (index 0), classic second (index 1), then alphabetical by id
    def sort_key(t: dict) -> Tuple[int, str]:
        tid = str(t.get("id", ""))
        if tid == "modern":
            return (0, tid)
        if tid == "classic":
            return (1, tid)
        return (2, tid)

    themes.sort(key=sort_key)
    return accents_spec, themes


def verify_catalog(accents_spec: dict, themes: List[dict], allow_invalid: bool = False) -> None:
    white = (1.0, 1.0, 1.0, 1.0)
    for acc_name, acc in accents_spec["accents"].items():
        for key in ("lightFill", "darkFill", "hcLightFill", "hcDarkFill"):
            rgba = parse_hex_rgba(acc[key])
            cr = contrast_ratio(white, rgba)
            if cr < 4.5:
                raise AssertionError(
                    f"WCAG FAIL: white on accent {acc_name}.{key} contrast={cr:.2f} < 4.5"
                )

    seen_ids = set()
    for theme in themes:
        tid = theme.get("id")
        if not tid or not isinstance(tid, str):
            raise AssertionError(f"Theme missing string 'id': {theme.get('_source')}")
        if tid in seen_ids:
            raise AssertionError(f"Duplicate theme id '{tid}'")
        seen_ids.add(tid)

        if allow_invalid:
            continue

        if theme.get("$schema_version") != 2:
            raise AssertionError(f"Theme '{tid}' has unsupported $schema_version")
        if "defaultBackdropBlur" not in theme or not isinstance(theme["defaultBackdropBlur"], bool):
            raise AssertionError(f"Theme '{tid}' missing boolean top-level 'defaultBackdropBlur'")
        options = set(theme.get("options", []))
        has_blur_opt = "backdropBlur" in options
        if not has_blur_opt and theme["defaultBackdropBlur"]:
            raise AssertionError(
                f"Theme '{tid}' sets defaultBackdropBlur=true without 'backdropBlur' option"
            )

        for req_m in REQUIRED_METRICS:
            if req_m not in theme.get("metrics", {}):
                raise AssertionError(f"Theme '{tid}' missing required metric '{req_m}'")

        styles = theme.get("styles", {})
        for part, allowed in KNOWN_STYLE_VALUES.items():
            val = styles.get(part)
            if val not in allowed:
                raise AssertionError(
                    f"Theme '{tid}' style '{part}'='{val}' not in {sorted(allowed)}"
                )

        if has_blur_opt:
            mats = theme.get("materials", {})
            for mat_name in MATERIAL_IDS:
                if mat_name not in mats:
                    raise AssertionError(f"Theme '{tid}' missing material '{mat_name}'")

        for app_name, colors in theme["appearances"].items():
            for req_c in REQUIRED_COLOR_TOKENS:
                if req_c not in colors:
                    raise AssertionError(
                        f"Theme '{tid}'/{app_name} missing required color '{req_c}'"
                    )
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
                        f"WCAG FAIL: {tid}/{app_name} labelColor vs {bg_key} = {cr_pri:.2f}"
                    )
                if cr_sec < 4.5:
                    raise AssertionError(
                        f"WCAG FAIL: {tid}/{app_name} secondaryLabelColor vs {bg_key} = {cr_sec:.2f}"
                    )
            sel_bg = parse_hex_rgba(colors["selectedContentBackgroundColor"])
            cr_sel = contrast_ratio(white, sel_bg)
            if cr_sel < 4.5:
                raise AssertionError(
                    f"WCAG FAIL: {tid}/{app_name} white vs selectedContentBackgroundColor = {cr_sel:.2f}"
                )

    if "modern" not in seen_ids:
        raise AssertionError("Catalog MUST include a 'modern' theme")


def compile_hthm(accents_spec: dict, themes: List[dict], version_override: int | None = None) -> bytes:
    str_buf = bytearray()
    str_map: Dict[str, int] = {}

    def intern(s: str) -> int:
        if s in str_map:
            return str_map[s]
        off = len(str_buf)
        str_buf.extend(s.encode("utf-8") + b"\x00")
        str_map[s] = off
        return off

    theme_records: List[bytes] = []
    color_records: List[bytes] = []
    metric_records: List[bytes] = []
    accent_records: List[bytes] = []
    material_records: List[bytes] = []
    style_records: List[bytes] = []
    option_records: List[bytes] = []

    default_theme_id = accents_spec.get("defaultThemeId", "modern")
    default_theme_index = 0

    for t_idx, theme in enumerate(themes):
        tid = theme["id"]
        tname = theme.get("name", tid)
        if tid == default_theme_id:
            default_theme_index = t_idx
        legacy_fam = int(theme.get("legacyFamily", 0xFFFFFFFF))
        t_flags = 1 if theme.get("defaultBackdropBlur", False) else 0
        theme_records.append(
            struct.pack("<IIIII", t_idx, legacy_fam, intern(tid), intern(tname), t_flags)
        )

        for app_name, colors in theme.get("appearances", {}).items():
            if app_name not in APPEARANCE_IDS:
                continue
            app_id = APPEARANCE_IDS[app_name]
            for cname, chex in sorted(colors.items()):
                r, g, b, a = parse_hex_rgba(chex)
                off = intern(cname)
                h = fnv1a64(cname)
                color_records.append(
                    struct.pack("<BBHIQffff", t_idx, app_id, 0, off, h, r, g, b, a)
                )

        # Merge metrics + shadows into scalar metric table (shadows prefixed with shadow.)
        all_metrics = dict(theme.get("metrics", {}))
        for sname, sval in theme.get("shadows", {}).items():
            all_metrics[f"shadow.{sname}"] = sval

        for mname, mval in sorted(all_metrics.items()):
            off = intern(mname)
            h = fnv1a64(mname)
            metric_records.append(
                struct.pack("<B3xIQd", t_idx, off, h, float(mval))
            )

        for mat_name, mat in sorted(theme.get("materials", {}).items()):
            if mat_name not in MATERIAL_IDS:
                continue
            mat_id = MATERIAL_IDS[mat_name]
            lr, lg, lb, _ = parse_hex_rgba(mat["lightTint"])
            dr, dg, db, _ = parse_hex_rgba(mat["darkTint"])
            material_records.append(
                struct.pack(
                    "<BBHfffffffffff",
                    t_idx,
                    mat_id,
                    0,
                    float(mat["blurRadius"]),
                    float(mat["saturation"]),
                    float(mat["cornerRadius"]),
                    lr,
                    lg,
                    lb,
                    float(mat["lightOpacity"]),
                    dr,
                    dg,
                    db,
                    float(mat["darkOpacity"]),
                )
            )

        for part, sval in sorted(theme.get("styles", {}).items()):
            style_records.append(
                struct.pack("<B3xIQI", t_idx, intern(part), fnv1a64(part), intern(str(sval)))
            )

        for opt in theme.get("options", []):
            option_records.append(
                struct.pack("<B3xIQ", t_idx, intern(str(opt)), fnv1a64(str(opt)))
            )

    for acc_name, acc in sorted(accents_spec["accents"].items(), key=lambda kv: kv[1]["id"]):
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

    header_size = 52  # 13 * uint32_t
    themes_blob = b"".join(theme_records)
    colors_blob = b"".join(color_records)
    metrics_blob = b"".join(metric_records)
    accents_blob = b"".join(accent_records)
    materials_blob = b"".join(material_records)
    styles_blob = b"".join(style_records)
    options_blob = b"".join(option_records)

    str_off = (
        header_size
        + len(themes_blob)
        + len(colors_blob)
        + len(metrics_blob)
        + len(accents_blob)
        + len(materials_blob)
        + len(styles_blob)
        + len(options_blob)
    )
    default_theme = themes[default_theme_index] if themes else {}
    flags = 1 if default_theme.get("defaultBackdropBlur", False) else 0
    ver = HTHM_VERSION if version_override is None else version_override

    header = struct.pack(
        "<IIIIIIIIIIIII",
        HTHM_MAGIC,
        ver,
        flags,
        len(theme_records),
        len(color_records),
        len(metric_records),
        len(accent_records),
        len(material_records),
        len(style_records),
        len(option_records),
        str_off,
        len(str_buf),
        default_theme_index,
    )
    return (
        header
        + themes_blob
        + colors_blob
        + metrics_blob
        + accents_blob
        + materials_blob
        + styles_blob
        + options_blob
        + bytes(str_buf)
    )


def _u8(v: float) -> int:
    return max(0, min(255, int(round(v * 255.0))))


def emit_fallback_header(out_path: Path, accents_spec: dict, modern_theme: dict) -> None:
    blob = compile_hthm(accents_spec, [modern_theme])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "/* Auto-generated at build time from Resources/HarmonyTheme/modern.json. Do not commit. */",
        "#ifndef EDEN_HARMONY_THEME_FALLBACK_H",
        "#define EDEN_HARMONY_THEME_FALLBACK_H",
        "#include <stddef.h>",
        "#include <stdint.h>",
        f"static const uint8_t kHarmonyThemeFallbackBlob[{len(blob)}] = {{",
    ]
    for i in range(0, len(blob), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in blob[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("#ifdef EDEN_HARMONY_FALLBACK_SL_DATA")
    def_blur = 1 if modern_theme.get("defaultBackdropBlur", False) else 0
    has_blur = 1 if "backdropBlur" in modern_theme.get("options", []) else 0
    win_cr = float(modern_theme.get("metrics", {}).get("windowCornerRadius", 10.0))
    bevel = float(modern_theme.get("metrics", {}).get("bevelStrength", 0.0))
    glossy_ctl = 1 if modern_theme.get("styles", {}).get("window.controls") == "glossy" else 0
    classic_win = 1 if modern_theme.get("styles", {}).get("window.style") == "classic" else 0
    lines.append(f"#define HARMONY_FALLBACK_DEFAULT_BLUR {def_blur}")
    lines.append(f"#define HARMONY_FALLBACK_SUPPORTS_BLUR {has_blur}")
    lines.append(f"#define HARMONY_FALLBACK_WIN_CORNER_RADIUS {win_cr:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_BEVEL_STRENGTH {bevel:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_WINDOW_CONTROLS_GLOSSY {glossy_ctl}")
    lines.append(f"#define HARMONY_FALLBACK_WINDOW_STYLE_CLASSIC {classic_win}")
    menu_metrics = modern_theme.get("metrics", {})
    menu_styles = modern_theme.get("styles", {})
    menu_h = float(menu_metrics.get("menuBarHeight", 30.0))
    menu_sel_r = float(menu_metrics.get("menuBarSelectionRadius", 12.0))
    menu_sel_y = float(menu_metrics.get("menuBarSelectionInsetY", 3.0))
    menu_shadow_h = float(menu_metrics.get("menuBarShadowHeight", 0.0))
    glass_tinted_lift = float(menu_metrics.get("glassTintedLift", 0.65))
    menu_classic = 1 if menu_styles.get("menuBar.style") == "classic" else 0
    lines.append(f"#define HARMONY_FALLBACK_MENUBAR_HEIGHT {menu_h:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_MENUBAR_SELECTION_RADIUS {menu_sel_r:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_MENUBAR_SELECTION_INSET_Y {menu_sel_y:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_MENUBAR_SHADOW_HEIGHT {menu_shadow_h:.2f}f")
    lines.append(f"#define HARMONY_FALLBACK_MENUBAR_STYLE_CLASSIC {menu_classic}")
    lines.append(f"#define HARMONY_FALLBACK_GLASS_TINTED_LIFT {glass_tinted_lift:.2f}f")
    mats = modern_theme.get("materials", {})
    for mat_name, mat_id in sorted(MATERIAL_IDS.items(), key=lambda kv: kv[1]):
        m = mats[mat_name]
        lr, lg, lb, _ = parse_hex_rgba(m["lightTint"])
        dr, dg, db, _ = parse_hex_rgba(m["darkTint"])
        macro = f"HARMONY_FALLBACK_MAT_{mat_id}"
        lines.append(
            f"#define {macro}_INIT "
            f"{{ {float(m['blurRadius']):.2f}f, {float(m['saturation']):.2f}f, "
            f"{float(m['cornerRadius']):.2f}f, "
            f"{_u8(lr)}, {_u8(lg)}, {_u8(lb)}, {float(m['lightOpacity']):.2f}f, "
            f"{_u8(dr)}, {_u8(dg)}, {_u8(db)}, {float(m['darkOpacity']):.2f}f }}"
        )
    light_app = modern_theme["appearances"]["Light"]
    dark_app = modern_theme["appearances"]["Dark"]
    for prefix, app in (("LIGHT", light_app), ("DARK", dark_app)):
        for key, suf in (
            ("windowTitlebarTopFocused", "TB_TOP_FOC"),
            ("windowTitlebarBottomFocused", "TB_BOT_FOC"),
            ("windowTitlebarTopUnfocused", "TB_TOP_UNF"),
            ("windowTitlebarBottomUnfocused", "TB_BOT_UNF"),
            ("windowTitlebarSeparatorColor", "TB_SEP"),
            ("windowControlCloseFill", "CTL_CLOSE_FILL"),
            ("windowControlCloseStroke", "CTL_CLOSE_STROKE"),
            ("windowControlMinimizeFill", "CTL_MIN_FILL"),
            ("windowControlMinimizeStroke", "CTL_MIN_STROKE"),
            ("windowControlZoomFill", "CTL_ZOOM_FILL"),
            ("windowControlZoomStroke", "CTL_ZOOM_STROKE"),
        ):
            r, g, b, _ = parse_hex_rgba(app[key])
            lines.append(f"#define HARMONY_FALLBACK_{prefix}_{suf} {{ {_u8(r)}, {_u8(g)}, {_u8(b)} }}")
    for key, suf in (
        ("windowTitlebarBackdropWashFocused", "WASH_FOC"),
        ("windowTitlebarBackdropWashUnfocused", "WASH_UNF"),
    ):
        r, g, b, a = parse_hex_rgba(light_app[key])
        lines.append(f"#define HARMONY_FALLBACK_{suf} {{ {_u8(r)}, {_u8(g)}, {_u8(b)}, {_u8(a)} }}")
    for prefix, app in (("LIGHT", light_app), ("DARK", dark_app)):
        for key, suf in (
            ("windowTitlebarCrownHighlightFocused", "CROWN_FOC_A"),
            ("windowTitlebarCrownHighlightUnfocused", "CROWN_UNF_A"),
        ):
            _, _, _, a = parse_hex_rgba(app[key])
            lines.append(f"#define HARMONY_FALLBACK_{prefix}_{suf} {_u8(a)}")
    hcl_app = modern_theme["appearances"]["HighContrastLight"]
    hcd_app = modern_theme["appearances"]["HighContrastDark"]
    for prefix, app in (
        ("LIGHT", light_app),
        ("DARK", dark_app),
        ("HCL", hcl_app),
        ("HCD", hcd_app),
    ):
        for key, suf in (
            ("menuBarTopColor", "MB_TOP"),
            ("menuBarBottomColor", "MB_BOTTOM"),
            ("menuBarSeparatorColor", "MB_SEPARATOR"),
            ("menuBarCrownColor", "MB_CROWN"),
            ("menuBarShadowColor", "MB_SHADOW"),
            ("menuBarSelectionTopColor", "MB_SELECTION_TOP"),
            ("menuBarSelectionBottomColor", "MB_SELECTION_BOTTOM"),
        ):
            r, g, b, a = parse_hex_rgba(app.get(key, "#00000000"))
            lines.append(
                f"#define HARMONY_FALLBACK_{prefix}_{suf} {{ {_u8(r)}, {_u8(g)}, {_u8(b)}, {_u8(a)} }}"
            )
    lines.append("#endif /* EDEN_HARMONY_FALLBACK_SL_DATA */")
    lines.append("#endif /* EDEN_HARMONY_THEME_FALLBACK_H */")
    content = "\n".join(lines) + "\n"
    if out_path.is_file() and out_path.read_text(encoding="utf-8") == content:
        return
    out_path.write_text(content, encoding="utf-8")


def stage_bundle(sysroot: Path, car_bytes: bytes, default_blur: bool) -> None:
    bundle = sysroot / "System/Library/CoreServices/SystemAppearance.bundle"
    res = bundle / "Contents/Resources"
    res.mkdir(parents=True, exist_ok=True)

    info_plist = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleIdentifier": "org.edenos.Harmony",
        "CFBundleName": "SystemAppearance",
        "CFBundlePackageType": "BNDL",
        "CFBundleShortVersionString": "2.0",
        "CFBundleVersion": "2",
        "EdenHarmonyDefaultThemeId": "modern",
        "EdenHarmonyDefaultThemeFamily": "Modern",
        "EdenHarmonyDefaultAccent": "Teal",
        "EdenHarmonyDefaultBackdropBlur": bool(default_blur),
    }
    import plistlib

    with open(bundle / "Contents/Info.plist", "wb") as f:
        plistlib.dump(info_plist, f, fmt=plistlib.FMT_XML)

    car_path = res / "HarmonyTheme.car"
    car_path.write_bytes(car_bytes)


def main() -> int:
    ap = argparse.ArgumentParser(description="Compile EdenOS HarmonyTheme.car (HTHM v2)")
    ap.add_argument("--arch", choices=("arm64", "amd64", "both"), default="both")
    ap.add_argument(
        "--sysroot",
        default=None,
        help="Explicit sysroot directory (overrides ../build/sysroot-<arch>; requires single --arch)",
    )
    ap.add_argument(
        "--themes-dir",
        default=None,
        help="Directory of per-theme JSON files (default: Resources/HarmonyTheme)",
    )
    ap.add_argument(
        "--output",
        default=None,
        help="Write compiled HarmonyTheme.car directly to this path instead of staging sysroots",
    )
    ap.add_argument(
        "--emit-fallback-header",
        default=None,
        help="Emit build-time C fallback header generated from modern.json",
    )
    ap.add_argument(
        "--fallback-only",
        action="store_true",
        help="Only emit the fallback header without staging sysroots",
    )
    ap.add_argument(
        "--allow-invalid",
        action="store_true",
        help="Skip strict validation (for negative unit tests)",
    )
    ap.add_argument(
        "--version-override",
        type=int,
        default=None,
        help="Override HTHM header version (for negative unit tests)",
    )
    args = ap.parse_args()

    if args.sysroot and args.arch == "both":
        ap.error("--sysroot requires --arch arm64 or --arch amd64")

    root = Path(__file__).resolve().parent.parent
    build = root.parent / "build"
    themes_dir = Path(args.themes_dir) if args.themes_dir else (root / "Resources/HarmonyTheme")

    accents_spec, themes = load_theme_dir(themes_dir)
    verify_catalog(accents_spec, themes, allow_invalid=args.allow_invalid)

    modern = next(t for t in themes if t["id"] == "modern")
    if args.emit_fallback_header:
        emit_fallback_header(Path(args.emit_fallback_header), accents_spec, modern)
        if args.fallback_only:
            return 0
    elif not args.output:
        emit_fallback_header(build / "generated/HarmonyThemeFallback.h", accents_spec, modern)

    car_bytes = compile_hthm(accents_spec, themes, version_override=args.version_override)

    if args.output:
        out_p = Path(args.output)
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_bytes(car_bytes)
        return 0

    default_tid = accents_spec.get("defaultThemeId", "modern")
    default_theme = next((t for t in themes if t["id"] == default_tid), themes[0])
    default_blur = bool(default_theme.get("defaultBackdropBlur", False))
    arches = ("arm64", "amd64") if args.arch == "both" else (args.arch,)
    for arch in arches:
        sysroot = Path(args.sysroot) if args.sysroot else (build / f"sysroot-{arch}")
        stage_bundle(sysroot, car_bytes, default_blur)
        ids = ", ".join(t["id"] for t in themes)
        print(
            f"HarmonyTheme [{arch}]: staged HarmonyTheme.car v{HTHM_VERSION} "
            f"({len(car_bytes)} bytes, themes=[{ids}], WCAG AA verified, "
            f"defaultBackdropBlur={str(default_blur).lower()})"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
