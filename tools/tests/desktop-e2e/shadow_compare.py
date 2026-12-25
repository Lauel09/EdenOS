#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026

Compare the same 2x window scene rendered by the software and Vulkan
compositors. Every RGB channel in the shadow support area outside both window
frames must be within two 8-bit levels. Window chrome/content is excluded;
the pre-existing Vulkan titlebar focus and corner differences are tracked
separately.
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


def in_window_rect(x: int, y: int) -> bool:
    for x0, y0, x1, y1 in WINDOW_RECTS:
        if x0 * 2 <= x < x1 * 2 and y0 * 2 <= y < y1 * 2:
            return True
    return False


def load(path: Path):
    return load_png(path) if path.suffix.lower() == ".png" else load_ppm(path)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("software")
    ap.add_argument("vulkan")
    ap.add_argument("--max-diff", type=int, default=MAX_DIFF)
    args = ap.parse_args()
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
    for sx0, sy0, sx1, sy1 in BOXES:
        for y in range(sy0 * 2, sy1 * 2):
            off = y * a.width * 3
            for x in range(sx0 * 2, sx1 * 2):
                if in_window_rect(x, y):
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
        f"COMPARE software-vs-vulkan max_channel_diff={worst} max_allowed={args.max_diff} "
        f"channels_over_limit={over} channels_checked={total} shadow_pixels={shadow_pixels} "
        f"worst_at={worst_at} {'PASS' if ok else 'FAIL'}"
    )
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
