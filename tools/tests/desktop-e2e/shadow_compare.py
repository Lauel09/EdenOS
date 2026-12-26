#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026

Compare the same 2x scene rendered by the software and Vulkan compositors.
Every RGB channel in each scene's shadow/foreground support box must be within
two 8-bit levels.

Scenes (logical 1280x800 points, measured at 2x):
  windows -- active/inactive titled windows on white; pixels inside the window
             frames are excluded so chrome/content focus differences do not
             contaminate the shadow comparison.
  dock    -- the Dock pill and its shadow support at the bottom of the screen.
  menu    -- the AppKit context menu (rounded shell panel + shadow).
  popup   -- the Sound menu-bar popover shell (rounded tint + shadow/rim).
  blur    -- two opt-in backdrop-blur material windows over a high-contrast
             colour pattern (backend blur-on software-vs-Vulkan comparison).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from png_verify import load_png, load_ppm  # noqa: E402

MAX_DIFF = 2
# Union of active + inactive titled windows and their shadow support at 2x,
# in logical screen points (white background outside is excluded).
BOXES = ((50, 190, 590, 600), (690, 190, 1230, 600))
# Titled window frame rects at 2x, in logical screen points; pixels inside
# these rects are chrome/content and not part of the shadow-area comparison.
WINDOW_RECTS = ((140, 248, 500, 500), (780, 248, 1140, 500))

SCENES = {
    "windows": {"boxes": BOXES, "exclude": WINDOW_RECTS},
    # Dock shadow support at the bottom centre of the 1280x800 desktop.
    "dock": {"boxes": ((340, 680, 940, 800),), "exclude": ()},
    # Context menu popped from the left ShadowDemo window (panel + shadow).
    "menu": {"boxes": ((295, 200, 585, 380),), "exclude": ()},
    # Sound menu-bar popover (rounded shell + shadow/rim) below the menu bar.
    "popup": {"boxes": ((885, 28, 1275, 350),), "exclude": ()},
    # Popover + HUD NSVisualEffectView backdrop windows over the pattern scene.
    "blur": {"boxes": ((510, 310, 750, 650),), "exclude": ()},
}


def in_rects(x: int, y: int, rects) -> bool:
    for x0, y0, x1, y1 in rects:
        if x0 * 2 <= x < x1 * 2 and y0 * 2 <= y < y1 * 2:
            return True
    return False


def load(path: Path):
    return load_png(path) if path.suffix.lower() == ".png" else load_ppm(path)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("software")
    ap.add_argument("vulkan")
    ap.add_argument("--scene", choices=sorted(SCENES), default="windows")
    ap.add_argument("--max-diff", type=int, default=MAX_DIFF)
    args = ap.parse_args()
    scene = SCENES[args.scene]
    exclude = scene["exclude"]
    a = load(Path(args.software))
    b = load(Path(args.vulkan))
    if (a.width, a.height) != (b.width, b.height):
        print(f"FAIL size differs: {a.width}x{a.height} vs {b.width}x{b.height}")
        return 1
    if a.width != 2560 or a.height != 1600:
        print(f"FAIL expected 2x 2560x1600, got {a.width}x{a.height}")
        return 1
    worst = 0
    over = 0
    total = 0
    shadow_pixels = 0
    worst_at = None
    for sx0, sy0, sx1, sy1 in scene["boxes"]:
        for y in range(sy0 * 2, sy1 * 2):
            off = y * a.width * 3
            for x in range(sx0 * 2, sx1 * 2):
                if in_rects(x, y, exclude):
                    continue
                shadow_pixels += 1
                p = off + x * 3
                for c in range(3):
                    d = abs(a.rgb[p + c] - b.rgb[p + c])
                    total += 1
                    if d > worst:
                        worst = d
                        worst_at = (x, y, c)
                    if d > args.max_diff:
                        over += 1
    ok = worst <= args.max_diff and shadow_pixels > 0
    print(
        f"COMPARE scene={args.scene} software-vs-vulkan max_channel_diff={worst} "
        f"max_allowed={args.max_diff} channels_over_limit={over} channels_checked={total} "
        f"shadow_pixels={shadow_pixels} worst_at={worst_at} {'PASS' if ok else 'FAIL'}"
    )
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
