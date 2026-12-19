#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
Generate built-in high-resolution (1920x1080) macOS-grade wallpapers for EdenOS.
Staged to /System/Library/Desktop Pictures/ in both arm64 and amd64 sysroots.
Uses only Python standard library (struct, zlib, math) for deterministic builds.
"""

import math
import os
import struct
import sys
import zlib


def write_png_rgb(path: str, width: int, height: int, row_fn) -> None:
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type 0 (None)
        raw.extend(row_fn(y, width, height))

    compressed = zlib.compress(bytes(raw), level=6)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit RGB

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", compressed))
        f.write(chunk(b"IEND", b""))


def clamp8(v: float) -> int:
    if v <= 0.0:
        return 0
    if v >= 255.0:
        return 255
    return int(v + 0.5)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def make_landscape_row_fn(sky_top, sky_mid, sky_bot, ridges, glow_color, glow_pos):
    """
    Precompute x-axis ridge profiles so 1920x1080 generation takes <1s per image.
    ridges: list of (base_y, amp1, freq1, phase1, amp2, freq2, phase2, color_rgb)
    """
    cache = {}

    def row_fn(y: int, w: int, h: int) -> bytes:
        if "profiles" not in cache:
            profs = []
            for base_y, a1, f1, p1, a2, f2, p2, col in ridges:
                ys = [
                    int(
                        (
                            base_y
                            + a1 * math.sin(f1 * (x / w) + p1)
                            + a2 * math.sin(f2 * (x / w) + p2)
                        )
                        * h
                    )
                    for x in range(w)
                ]
                profs.append((ys, col))
            cache["profiles"] = profs
            cache["gx"] = glow_pos[0] * w
            cache["gy"] = glow_pos[1] * h
            cache["inv_r2"] = 1.0 / ((0.42 * w) ** 2)

        profs = cache["profiles"]
        t = y / float(h - 1)
        if t < 0.55:
            st = t / 0.55
            sr = lerp(sky_top[0], sky_mid[0], st)
            sg = lerp(sky_top[1], sky_mid[1], st)
            sb = lerp(sky_top[2], sky_mid[2], st)
        else:
            st = (t - 0.55) / 0.45
            sr = lerp(sky_mid[0], sky_bot[0], st)
            sg = lerp(sky_mid[1], sky_bot[1], st)
            sb = lerp(sky_mid[2], sky_bot[2], st)

        gx = cache["gx"]
        gy = cache["gy"]
        inv_r2 = cache["inv_r2"]
        dy2 = (y - gy) * (y - gy)
        gr, gg, gb = glow_color

        row = bytearray(w * 3)
        for x in range(w):
            # Soft radial atmospheric glow
            d2 = (x - gx) * (x - gx) + dy2
            g = math.exp(-d2 * inv_r2) * 0.45
            r = sr + gr * g
            gn = sg + gg * g
            b = sb + gb * g

            # Layered mountain/wave silhouettes (back to front)
            for ys, col in profs:
                ry = ys[x]
                if y >= ry:
                    # Subtle depth shading down the ridge
                    depth = min(1.0, (y - ry) / (0.28 * h))
                    fade = 1.0 - 0.18 * depth
                    r = col[0] * fade
                    gn = col[1] * fade
                    b = col[2] * fade

            idx = x * 3
            row[idx] = clamp8(r)
            row[idx + 1] = clamp8(gn)
            row[idx + 2] = clamp8(b)
        return bytes(row)

    return row_fn


WALLPAPERS = {
    "Eden Horizon.png": make_landscape_row_fn(
        sky_top=(14, 34, 68),
        sky_mid=(36, 98, 158),
        sky_bot=(124, 194, 224),
        ridges=[
            (0.56, 0.055, 5.2, 0.4, 0.025, 11.5, 1.2, (46, 92, 138)),
            (0.66, 0.048, 4.1, 2.1, 0.022, 9.3, 0.5, (30, 66, 108)),
            (0.77, 0.040, 3.6, 4.0, 0.018, 8.7, 2.4, (19, 44, 78)),
            (0.88, 0.025, 2.8, 1.1, 0.012, 7.1, 3.3, (12, 27, 50)),
        ],
        glow_color=(140, 210, 255),
        glow_pos=(0.68, 0.34),
    ),
    "Eden Dawn.png": make_landscape_row_fn(
        sky_top=(48, 34, 82),
        sky_mid=(198, 92, 108),
        sky_bot=(250, 192, 128),
        ridges=[
            (0.58, 0.050, 4.6, 1.0, 0.022, 10.2, 2.1, (148, 72, 98)),
            (0.68, 0.045, 3.8, 3.2, 0.020, 8.4, 0.7, (104, 48, 82)),
            (0.79, 0.036, 3.2, 5.0, 0.016, 7.9, 1.8, (68, 32, 64)),
            (0.89, 0.022, 2.5, 2.2, 0.010, 6.2, 0.4, (40, 20, 46)),
        ],
        glow_color=(255, 214, 150),
        glow_pos=(0.35, 0.46),
    ),
    "Eden Forest.png": make_landscape_row_fn(
        sky_top=(18, 56, 54),
        sky_mid=(48, 118, 96),
        sky_bot=(156, 208, 174),
        ridges=[
            (0.55, 0.052, 5.0, 0.8, 0.024, 12.1, 1.7, (44, 98, 82)),
            (0.66, 0.046, 4.3, 2.6, 0.019, 9.8, 0.3, (28, 74, 62)),
            (0.77, 0.038, 3.5, 4.4, 0.016, 8.2, 2.9, (18, 52, 44)),
            (0.88, 0.024, 2.9, 1.5, 0.011, 6.8, 1.1, (11, 33, 29)),
        ],
        glow_color=(185, 240, 205),
        glow_pos=(0.52, 0.36),
    ),
    "Eden Midnight.png": make_landscape_row_fn(
        sky_top=(8, 11, 24),
        sky_mid=(20, 30, 62),
        sky_bot=(48, 66, 116),
        ridges=[
            (0.57, 0.054, 4.8, 1.4, 0.024, 10.7, 0.6, (28, 40, 76)),
            (0.68, 0.044, 4.0, 3.1, 0.018, 9.0, 2.2, (19, 28, 56)),
            (0.79, 0.035, 3.3, 4.9, 0.015, 7.6, 1.0, (12, 18, 38)),
            (0.89, 0.022, 2.6, 0.7, 0.010, 6.0, 2.8, (8, 11, 24)),
        ],
        glow_color=(96, 132, 235),
        glow_pos=(0.62, 0.32),
    ),
}


def main() -> int:
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    os.makedirs(out_dir, exist_ok=True)
    w, h = 1920, 1080
    for name, fn in WALLPAPERS.items():
        dst = os.path.join(out_dir, name)
        write_png_rgb(dst, w, h, fn)
        sz = os.path.getsize(dst)
        print(f"Generated {dst} ({w}x{h}, {sz} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
