#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026

Capture the shadow-parity 2x screenshots from a live EdenOS desktop running
ShadowDemo.app: active/inactive titled windows on white, NSPopover, context
menu, Sound popover, the Dock context menu, a frame taken while a window is
being dragged, and close-ups of the Dock corners. Also stores raw PPM frames
for the software-vs-Vulkan pixel comparison.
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


def dock_settings_xy(serial: Path) -> tuple[float, float]:
    """Locate the Settings Dock tile from the latest DOCK-LAYOUT line, with fallback."""
    try:
        from gui_probes import dock_tile_pos, parse_dock_layout
        layout = parse_dock_layout(serial.read_text(errors="replace"))
        x, y = dock_tile_pos(layout, "System Settings")
        return float(x), float(y)
    except Exception:
        return 604.0, 756.0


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


def save_px_crop(img: FrameImage, out_dir: Path, name: str,
                 box: tuple[int, int, int, int]) -> None:
    x0, y0, x1, y1 = img.clamp_bbox(box)
    write_png(FrameImage(x1 - x0, y1 - y0, img.region_bytes((x0, y0, x1, y1))),
              out_dir / f"{name}.png")


def hconcat(a: FrameImage, b: FrameImage, gap: int = 24) -> FrameImage:
    height = max(a.height, b.height)
    width = a.width + gap + b.width

    def row_for(img: FrameImage, y: int) -> bytes:
        if y >= img.height:
            return b"\xff" * (img.width * 3)
        return img.rgb[y * img.width * 3:(y + 1) * img.width * 3]

    gap_row = b"\xff" * (gap * 3)
    rows = []
    for y in range(height):
        rows.append(row_for(a, y) + gap_row + row_for(b, y))
    return FrameImage(width, height, b"".join(rows))


def find_dock_box(img: FrameImage) -> tuple[int, int, int, int]:
    """Locate the Dock by finding non-white pixels in the lower screen area."""
    # The ShadowDemo background is pure white; the Dock is the only non-white
    # object in the bottom quarter at 2x.
    y_start = int(img.height * 0.78)
    x0, y0, x1, y1 = img.width, img.height, 0, 0
    stride = img.width * 3
    buf = img.rgb
    for y in range(y_start, img.height):
        off = y * stride
        for x in range(img.width):
            p = off + x * 3
            if buf[p] < 252 or buf[p + 1] < 252 or buf[p + 2] < 252:
                if x < x0:
                    x0 = x
                if x > x1:
                    x1 = x
                if y < y0:
                    y0 = y
                y1 = y
    if x1 <= x0 or y1 <= y0:
        raise RuntimeError("could not locate Dock in screenshot")
    return x0, y0, x1 + 1, y1 + 1


def save_dock_closeups(img: FrameImage, out_dir: Path) -> None:
    x0, y0, x1, y1 = find_dock_box(img)
    save_px_crop(img, out_dir, "shadow-2x-dock",
                 (max(0, x0 - 32), max(0, y0 - 24), min(img.width, x1 + 32),
                  min(img.height, y1 + 24)))
    cw = 148
    left = (max(0, x0 - 36), max(0, y0 - 32), min(img.width, x0 + cw),
            min(img.height, y1 + 20))
    right = (max(0, x1 - cw), max(0, y0 - 32), min(img.width, x1 + 36),
             min(img.height, y1 + 20))
    lb = img.clamp_bbox(left)
    rb = img.clamp_bbox(right)
    limg = FrameImage(lb[2] - lb[0], lb[3] - lb[1], img.region_bytes(lb))
    rimg = FrameImage(rb[2] - rb[0], rb[3] - rb[1], img.region_bytes(rb))
    write_png(limg, out_dir / "shadow-2x-dock-corner-left.png")
    write_png(rimg, out_dir / "shadow-2x-dock-corner-right.png")
    write_png(hconcat(limg, rimg), out_dir / "shadow-2x-dock-corners.png")


def capture_drag(q: QMPDriver, out_dir: Path, raw_dir: Path | None) -> FrameImage:
    """Press and drag the active titled window, capturing while still held."""
    # Left titled window titlebar is at logical y 248..280 (top-origin).
    # Grab near its right end, well clear of the traffic-light buttons.
    x0, y0 = 440.0, 264.0
    x1, y1 = 560.0, 354.0
    q.move_abs(x0, y0)
    time.sleep(0.15)
    q.button("left", True)
    time.sleep(0.08)
    for i in range(1, 13):
        t = i / 12.0
        q.move_abs(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)
        time.sleep(0.025)
    time.sleep(0.25)
    dragged = shot(q, out_dir, "shadow-2x-drag", raw_dir)
    q.button("left", False)
    time.sleep(0.25)
    # Drag the window back to its starting frame so the following popover and
    # context-menu shots keep their fixed screen coordinates.
    q.button("left", True)
    time.sleep(0.08)
    for i in range(1, 13):
        t = i / 12.0
        q.move_abs(x1 + (x0 - x1) * t, y1 + (y0 - y1) * t)
        time.sleep(0.025)
    q.button("left", False)
    time.sleep(0.35)
    return dragged


def bring_shadowdemo_front(q: QMPDriver) -> None:
    """Click an empty left content area (not a button) to keep ShadowDemo key
    and frontmost before pointer-sensitive scenes."""
    logical_click(q, 165.0, 455.0)
    time.sleep(0.4)


def capture(q: QMPDriver, out_dir: Path, raw_dir: Path | None, full: bool,
            serial: Path | None = None) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    # Left titled window content at (140,300,360,220) AppKit bottom-left.
    # Popover button centre: (239, 476) bottom-left -> (239, 324) from the top.
    # Context menu button centre: (401, 476) bottom-left -> (401, 324) top.
    popover_xy = (239.0, 324.0)
    menu_xy = (401.0, 324.0)
    time.sleep(0.4)
    # Bring ShadowDemo key and frontmost by clicking an empty lower-left content
    # area (not a button).
    bring_shadowdemo_front(q)
    time.sleep(0.3)
    active = shot(q, out_dir, "shadow-2x-active-inactive", raw_dir, keep_ppm=True)
    save_crop(active, out_dir, "shadow-2x-active-on-white", 2, (60, 200, 580, 590))
    save_crop(active, out_dir, "shadow-2x-inactive-on-white", 2, (700, 200, 1220, 590))
    save_dock_closeups(active, out_dir)
    # Capture the live drag while the active window still owns pointer focus,
    # before popovers/menus can leave a modal grab or swallowed press behind.
    bring_shadowdemo_front(q)
    capture_drag(q, out_dir, raw_dir)
    if not full:
        return

    bring_shadowdemo_front(q)
    logical_click(q, *popover_xy)
    # AppKit's new popover window may take a couple of frames to present on
    # the software-rasterized Vulkan compositor.
    time.sleep(2.0)
    shot(q, out_dir, "shadow-2x-nspopover", raw_dir)
    logical_click(q, *popover_xy)  # application-defined toggle closes NSPopover
    time.sleep(0.5)

    bring_shadowdemo_front(q)
    logical_click(q, *menu_xy)
    time.sleep(1.2)
    shot(q, out_dir, "shadow-2x-context-menu", raw_dir)
    q.press_esc()
    time.sleep(0.5)

    # SystemUIServer status items need real hover motion before the click.
    # The Sound item is centred at logical x=1084 (2x x=2168).
    bring_shadowdemo_front(q)
    for sx in (1000.0, 1020.0, 1040.0, 1060.0, 1084.0):
        q.move_abs(sx, 13.0)
        time.sleep(0.06)
    time.sleep(0.25)
    logical_click(q, 1084.0, 13.0)
    time.sleep(1.5)
    shot(q, out_dir, "shadow-2x-sound-popover", raw_dir)
    q.press_esc()
    time.sleep(0.5)

    dock_xy = dock_settings_xy(serial) if serial is not None else (604.0, 756.0)
    logical_click(q, *dock_xy, button="right")  # Dock context menu (Settings tile)
    time.sleep(1.2)
    shot(q, out_dir, "shadow-2x-dock-context-menu", raw_dir)
    q.press_esc()
    time.sleep(0.3)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--qmp", required=True)
    ap.add_argument("--serial", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--raw", default="")
    ap.add_argument("--minimal", action="store_true", help="only active/inactive frame")
    ap.add_argument("--scene", choices=("full", "blur"), default="full",
                    help="blur captures only the opt-in backdrop-blur pattern scene")
    ap.add_argument("--timeout", type=float, default=90.0)
    args = ap.parse_args()
    q = QMPDriver.connect_unix(args.qmp)
    wait_ready(Path(args.serial), args.timeout)
    raw = Path(args.raw) if args.raw else None
    if args.scene == "blur":
        out_dir = Path(args.out)
        out_dir.mkdir(parents=True, exist_ok=True)
        time.sleep(1.0)
        shot(q, out_dir, "shadow-2x-blur", raw, keep_ppm=True)
        print("CAPTURE PASS", args.out)
        return 0
    capture(q, Path(args.out), raw, not args.minimal, Path(args.serial))
    print("CAPTURE PASS", args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
