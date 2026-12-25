#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026

Capture the shadow-parity 2x screenshots from a live EdenOS desktop running
ShadowDemo.app: active/inactive titled windows on white, NSPopover, context
menu, Sound popover and the Dock context menu. Also stores raw PPM frames for
the software-vs-Vulkan pixel comparison.
"""
from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from png_verify import FrameImage, write_png  # noqa: E402
from qmp_driver import QMPDriver  # noqa: E402


def logical_click(q: QMPDriver, x: float, y: float, button: str = "left") -> None:
    q.move_abs(x, y)
    time.sleep(0.12)
    q.button(button, True)
    time.sleep(0.10)
    q.button(button, False)


def wait_ready(serial: Path, timeout: float) -> None:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if serial.exists() and "SHADOWDEMO ready" in serial.read_text(errors="replace"):
            return
        time.sleep(0.2)
    raise RuntimeError("ShadowDemo did not report SHADOWDEMO ready on serial")


def shot(q: QMPDriver, out_dir: Path, name: str, raw_dir: Path | None = None,
         keep_ppm: bool = False) -> FrameImage:
    png = out_dir / f"{name}.png"
    ppm = png.with_suffix(".ppm")
    q.execute("screendump", {"filename": str(ppm)})
    from png_verify import load_ppm
    img = load_ppm(ppm)
    write_png(img, png)
    if raw_dir is not None:
        raw_dir.mkdir(parents=True, exist_ok=True)
        write_png(img, raw_dir / f"{name}.png")
        shutil_copy(ppm, raw_dir / f"{name}.ppm")
    if not keep_ppm:
        ppm.unlink(missing_ok=True)
    return img


def shutil_copy(src: Path, dst: Path) -> None:
    import shutil
    shutil.copyfile(src, dst)


def save_crop(img: FrameImage, out_dir: Path, name: str, scale: int,
              box: tuple[int, int, int, int]) -> None:
    x0, y0, x1, y1 = (v * scale for v in box)
    w, h = x1 - x0, y1 - y0
    write_png(FrameImage(w, h, img.region_bytes((x0, y0, x1, y1))), out_dir / f"{name}.png")


def capture(q: QMPDriver, out_dir: Path, raw_dir: Path | None, full: bool) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    # Left titled window content at (140,300,360,220) AppKit bottom-left.
    # Popover button centre: (239, 476) bottom-left -> (239, 324) from the top.
    # Context menu button centre: (401, 476) bottom-left -> (401, 324) top.
    popover_xy = (239.0, 324.0)
    menu_xy = (401.0, 324.0)
    time.sleep(0.8)
    # Bring ShadowDemo above the auto-started Alacritty window by clicking an
    # empty lower-left content area (not a button).
    logical_click(q, 165.0, 455.0)
    time.sleep(0.6)
    active = shot(q, out_dir, "shadow-2x-active-inactive", raw_dir, keep_ppm=True)
    save_crop(active, out_dir, "shadow-2x-active-on-white", 2, (60, 200, 580, 590))
    save_crop(active, out_dir, "shadow-2x-inactive-on-white", 2, (700, 200, 1220, 590))
    if not full:
        return

    logical_click(q, *popover_xy)
    time.sleep(0.7)
    shot(q, out_dir, "shadow-2x-nspopover")
    logical_click(q, *popover_xy)  # application-defined toggle closes NSPopover
    time.sleep(0.4)

    logical_click(q, *menu_xy)
    time.sleep(0.7)
    shot(q, out_dir, "shadow-2x-context-menu")
    q.press_esc()
    time.sleep(0.4)

    # SystemUIServer status items need real hover motion before the click.
    # The Sound item is centred at logical x=1100 (2x x=2200).
    for sx in (1010.0, 1040.0, 1070.0, 1100.0):
        q.move_abs(sx, 13.0)
        time.sleep(0.06)
    time.sleep(0.25)
    q.button("left", True)
    time.sleep(0.08)
    q.button("left", False)
    time.sleep(0.7)
    shot(q, out_dir, "shadow-2x-sound-popover")
    q.press_esc()
    time.sleep(0.4)

    logical_click(q, 604.0, 756.0, button="right")  # Dock context menu (Settings tile)
    time.sleep(0.7)
    shot(q, out_dir, "shadow-2x-dock-context-menu")
    q.press_esc()
    time.sleep(0.3)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--qmp", required=True)
    ap.add_argument("--serial", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--raw", default="")
    ap.add_argument("--minimal", action="store_true", help="only active/inactive frame")
    ap.add_argument("--timeout", type=float, default=90.0)
    args = ap.parse_args()
    q = QMPDriver.connect_unix(args.qmp)
    wait_ready(Path(args.serial), args.timeout)
    raw = Path(args.raw) if args.raw else None
    capture(q, Path(args.out), raw, not args.minimal)
    print("CAPTURE PASS", args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
