#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
Stage the P8-FONT-2 permissive system font stack from SystemLibrary/Fonts/TTF/
into both arm64 and amd64 sysroots, pruning legacy AGPL-3.0 (URW)++, redundant
static Inter/JetBrainsMono, and synthetic EdenColorEmoji fonts.

Usage:
  python3 tools/stage-p7-fonts.py
"""
import hashlib
import os
import shutil
import struct
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT_SRC_DIR = os.path.join(REPO_ROOT, "SystemLibrary", "Fonts", "TTF")
BUILD_ROOT = os.path.normpath(os.path.join(REPO_ROOT, "..", "build"))
SYSROOTS = [
    os.path.join(BUILD_ROOT, "sysroot-arm64", "System", "Library", "Fonts"),
    os.path.join(BUILD_ROOT, "sysroot-amd64", "System", "Library", "Fonts"),
]

# Legacy / AGPL-3.0 / redundant font prefixes or filenames to prune from sysroots.
OBSOLETE_PREFIXES = (
    "C059-",
    "D050000L",
    "NimbusMonoPS-",
    "NimbusRoman-",
    "NimbusSans-",
    "NimbusSansNarrow-",
    "P052-",
    "StandardSymbolsPS",
    "URWBookman-",
    "URWGothic-",
    "Z003-",
    "Inter-",
    "InterDisplay-",
    "Font Awesome ",
)
OBSOLETE_EXACT = {
    "Inter.ttc",
    "EdenColorEmoji.ttf",
    "JetBrainsMono-Regular.ttf",
    "JetBrainsMono-Italic.ttf",
    "JetBrainsMono-Bold.ttf",
    "JetBrainsMono-BoldItalic.ttf",
    "SFHebrew.ttf",
}

EXPECTED_FONTS = sorted([
    "DejaVuSans-Bold.ttf",
    "DejaVuSans.ttf",
    "DejaVuSansMono-Bold.ttf",
    "DejaVuSansMono.ttf",
    "InterVariable-Italic.ttf",
    "InterVariable.ttf",
    "JetBrainsMono-Italic[wght].ttf",
    "JetBrainsMono[wght].ttf",
    "LiberationMono-Bold.ttf",
    "LiberationMono-BoldItalic.ttf",
    "LiberationMono-Italic.ttf",
    "LiberationMono-Regular.ttf",
    "LiberationSans-Bold.ttf",
    "LiberationSans-BoldItalic.ttf",
    "LiberationSans-Italic.ttf",
    "LiberationSans-Regular.ttf",
    "LiberationSerif-Bold.ttf",
    "LiberationSerif-BoldItalic.ttf",
    "LiberationSerif-Italic.ttf",
    "LiberationSerif-Regular.ttf",
    "Noto-COLRv1.ttf",
    "NotoSansBengali-Regular.ttf",
    "NotoSansDevanagari-Regular.ttf",
    "NotoSansGujarati-Regular.ttf",
    "NotoSansGurmukhi-Regular.ttf",
    "NotoSansKannada-Regular.ttf",
    "NotoSansMalayalam-Regular.ttf",
    "NotoSansSymbols2-Regular.ttf",
    "NotoSansTamil-Regular.ttf",
    "NotoSansTelugu-Regular.ttf",
    "SourceSerif4Variable-Italic.ttf",
    "SourceSerif4Variable-Roman.ttf",
])


def _is_obsolete(name: str) -> bool:
    return name in OBSOLETE_EXACT or name.startswith(OBSOLETE_PREFIXES)


def _sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def _verify_sfnt(path: str) -> set[str]:
    with open(path, "rb") as f:
        hdr = f.read(12)
        if len(hdr) < 12:
            raise ValueError(f"{path}: truncated SFNT header")
        sfnt_ver, num_tables = struct.unpack(">IH", hdr[:6])
        if sfnt_ver not in (0x00010000, 0x4F54544F):  # TrueType or OpenType CFF
            raise ValueError(f"{path}: invalid SFNT version 0x{sfnt_ver:08x}")
        tables = set()
        for _ in range(num_tables):
            rec = f.read(16)
            if len(rec) < 16:
                raise ValueError(f"{path}: truncated table directory")
            tables.add(rec[:4].decode("ascii", errors="replace"))
        return tables


def main() -> int:
    if not os.path.isdir(FONT_SRC_DIR):
        print(f"ERROR: source font dir missing: {FONT_SRC_DIR}", file=sys.stderr)
        return 1

    present = sorted(
        f for f in os.listdir(FONT_SRC_DIR)
        if f.endswith((".ttf", ".otf")) and not f.startswith(".")
    )
    missing = [f for f in EXPECTED_FONTS if f not in present]
    if missing:
        print(f"ERROR: missing expected permissive fonts in {FONT_SRC_DIR}: {missing}", file=sys.stderr)
        return 1

    # Validate SFNT tables & compute source hashes
    src_hashes = {}
    for name in present:
        if _is_obsolete(name):
            print(f"ERROR: obsolete/AGPL font still present in source tree: {name}", file=sys.stderr)
            return 1
        src = os.path.join(FONT_SRC_DIR, name)
        tables = _verify_sfnt(src)
        if "Variable" in name or "[wght]" in name:
            if "fvar" not in tables:
                print(f"ERROR: variable font {name} missing fvar table", file=sys.stderr)
                return 1
        if name == "Noto-COLRv1.ttf" and not ({"COLR", "CPAL"} <= tables):
            print(f"ERROR: {name} missing COLR/CPAL tables", file=sys.stderr)
            return 1
        src_hashes[name] = _sha256(src)

    total_bytes = sum(os.path.getsize(os.path.join(FONT_SRC_DIR, f)) for f in present)
    print(f"Verified {len(present)} permissive fonts ({total_bytes / (1024 * 1024):.2f} MiB) in {FONT_SRC_DIR}")

    for dest_dir in SYSROOTS:
        os.makedirs(dest_dir, exist_ok=True)
        pruned = 0
        for existing in list(os.listdir(dest_dir)):
            if _is_obsolete(existing):
                os.remove(os.path.join(dest_dir, existing))
                pruned += 1
        for name in present:
            shutil.copy2(os.path.join(FONT_SRC_DIR, name), os.path.join(dest_dir, name))
        print(f"Staged {len(present)} fonts (pruned {pruned} legacy files) into {dest_dir}")

    # Assert bit-exact dual-arch parity
    for name, expected_hash in src_hashes.items():
        for dest_dir in SYSROOTS:
            dst = os.path.join(dest_dir, name)
            if _sha256(dst) != expected_hash:
                print(f"ERROR: SHA-256 mismatch for {dst}", file=sys.stderr)
                return 1

    # Also prune legacy AGPL copies from CoreText.framework/Resources/Fonts if present
    for arch in ("arm64", "amd64"):
        ct_fonts = os.path.join(
            BUILD_ROOT, f"sysroot-{arch}", "System", "Library", "Frameworks",
            "CoreText.framework", "Resources", "Fonts",
        )
        if os.path.isdir(ct_fonts):
            for existing in list(os.listdir(ct_fonts)):
                if _is_obsolete(existing):
                    os.remove(os.path.join(ct_fonts, existing))
            for f in ("InterVariable.ttf", "LiberationSans-Regular.ttf", "LiberationSerif-Regular.ttf"):
                shutil.copy2(os.path.join(FONT_SRC_DIR, f), os.path.join(ct_fonts, f))

    print("Dual-arch (arm64 + amd64) permissive font parity verified: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
