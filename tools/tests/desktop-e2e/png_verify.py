# SPDX-License-Identifier: MPL-2.0
"""Deterministic PPM/PNG visual verification library for EdenOS desktop E2E tests.

Uses Python stdlib (zlib, struct, math) only -- zero third-party dependencies.
Provides:
  - PPM (P6) and 8-bit RGB/RGBA PNG loading
  - Minimal standards-compliant RGB PNG writing & PPM -> PNG conversion
  - Bounding-box mean RGB, pixel variance / non-blank check
  - Frame-to-frame pixel diff ratio & mean absolute channel difference
  - Color-cluster presence check
  - Deterministic CRC32 digest (full frame or bounding box)
  - Checkpoint writer (PNG + optional JSON metadata)
  - Built-in --self-test CLI mode
"""

from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys
import tempfile
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Optional, Tuple

BBox = Tuple[int, int, int, int]  # (x0, y0, x1, y1), half-open [x0, x1) x [y0, y1)
RGB = Tuple[int, int, int]


@dataclass
class FrameImage:
    width: int
    height: int
    rgb: bytes  # length == width * height * 3, row-major 8-bit RGB

    def __post_init__(self) -> None:
        expected = self.width * self.height * 3
        if len(self.rgb) != expected:
            raise ValueError(
                f"FrameImage buffer size mismatch: got {len(self.rgb)}, "
                f"expected {expected} ({self.width}x{self.height}x3)"
            )

    def clamp_bbox(self, bbox: Optional[BBox]) -> BBox:
        if bbox is None:
            return (0, 0, self.width, self.height)
        x0, y0, x1, y1 = bbox
        x0 = max(0, min(self.width, int(x0)))
        y0 = max(0, min(self.height, int(y0)))
        x1 = max(x0, min(self.width, int(x1)))
        y1 = max(y0, min(self.height, int(y1)))
        return (x0, y0, x1, y1)

    def pixel(self, x: int, y: int) -> RGB:
        if not (0 <= x < self.width and 0 <= y < self.height):
            raise IndexError(f"pixel ({x}, {y}) out of bounds ({self.width}x{self.height})")
        off = (y * self.width + x) * 3
        return (self.rgb[off], self.rgb[off + 1], self.rgb[off + 2])

    def region_bytes(self, bbox: Optional[BBox] = None) -> bytes:
        x0, y0, x1, y1 = self.clamp_bbox(bbox)
        if x0 == 0 and y0 == 0 and x1 == self.width and y1 == self.height:
            return self.rgb
        stride = self.width * 3
        row_len = (x1 - x0) * 3
        if row_len == 0 or y1 == y0:
            return b""
        parts = []
        base_x = x0 * 3
        for y in range(y0, y1):
            start = y * stride + base_x
            parts.append(self.rgb[start : start + row_len])
        return b"".join(parts)

    def crc32(self, bbox: Optional[BBox] = None) -> int:
        return zlib.crc32(self.region_bytes(bbox)) & 0xFFFFFFFF

    def mean_rgb(self, bbox: Optional[BBox] = None, step: int = 1) -> Tuple[float, float, float]:
        x0, y0, x1, y1 = self.clamp_bbox(bbox)
        step = max(1, int(step))
        sr = sg = sb = count = 0
        stride = self.width * 3
        buf = self.rgb
        for y in range(y0, y1, step):
            row = y * stride
            for x in range(x0, x1, step):
                o = row + x * 3
                sr += buf[o]
                sg += buf[o + 1]
                sb += buf[o + 2]
                count += 1
        if count == 0:
            return (0.0, 0.0, 0.0)
        return (sr / count, sg / count, sb / count)

    def variance_and_non_blank(
        self,
        bbox: Optional[BBox] = None,
        black_threshold: int = 8,
        min_non_black_ratio: float = 0.01,
        min_variance: float = 1.0,
        step: int = 2,
    ) -> Dict[str, object]:
        """Compute luminance variance and non-black pixel ratio in bbox."""
        x0, y0, x1, y1 = self.clamp_bbox(bbox)
        step = max(1, int(step))
        stride = self.width * 3
        buf = self.rgb

        total = 0
        non_black = 0
        sum_l = 0.0
        sum_l2 = 0.0

        for y in range(y0, y1, step):
            row = y * stride
            for x in range(x0, x1, step):
                o = row + x * 3
                r = buf[o]
                g = buf[o + 1]
                b = buf[o + 2]
                total += 1
                if r > black_threshold or g > black_threshold or b > black_threshold:
                    non_black += 1
                lum = 0.299 * r + 0.587 * g + 0.114 * b
                sum_l += lum
                sum_l2 += lum * lum

        if total == 0:
            return {
                "total_sampled": 0,
                "non_black_sampled": 0,
                "non_black_ratio": 0.0,
                "mean_luma": 0.0,
                "variance": 0.0,
                "stddev": 0.0,
                "is_non_blank": False,
            }

        mean_l = sum_l / total
        var = max(0.0, (sum_l2 / total) - (mean_l * mean_l))
        ratio = non_black / total
        is_non_blank = (ratio >= min_non_black_ratio) and (var >= min_variance)
        return {
            "total_sampled": total,
            "non_black_sampled": non_black,
            "non_black_ratio": round(ratio, 6),
            "mean_luma": round(mean_l, 3),
            "variance": round(var, 3),
            "stddev": round(math.sqrt(var), 3),
            "is_non_blank": is_non_blank,
        }

    def diff_ratio(
        self,
        other: "FrameImage",
        bbox: Optional[BBox] = None,
        channel_tol: int = 8,
        step: int = 1,
    ) -> Dict[str, object]:
        """Compare two same-size images within bbox and return pixel diff metrics."""
        if self.width != other.width or self.height != other.height:
            raise ValueError(
                f"Image dimension mismatch: {self.width}x{self.height} vs {other.width}x{other.height}"
            )
        x0, y0, x1, y1 = self.clamp_bbox(bbox)
        step = max(1, int(step))
        stride = self.width * 3
        a = self.rgb
        b = other.rgb

        total = 0
        diff_pixels = 0
        abs_sum = 0
        for y in range(y0, y1, step):
            row = y * stride
            for x in range(x0, x1, step):
                o = row + x * 3
                dr = abs(a[o] - b[o])
                dg = abs(a[o + 1] - b[o + 1])
                db = abs(a[o + 2] - b[o + 2])
                total += 1
                abs_sum += dr + dg + db
                if dr > channel_tol or dg > channel_tol or db > channel_tol:
                    diff_pixels += 1

        if total == 0:
            return {"diff_pixels": 0, "total_pixels": 0, "diff_ratio": 0.0, "mean_abs_diff": 0.0}
        return {
            "diff_pixels": diff_pixels,
            "total_pixels": total,
            "diff_ratio": round(diff_pixels / total, 6),
            "mean_abs_diff": round(abs_sum / (total * 3.0), 4),
        }

    def color_cluster_present(
        self,
        target_rgb: RGB,
        bbox: Optional[BBox] = None,
        tol: int = 20,
        min_pixels: int = 16,
        step: int = 1,
    ) -> Dict[str, object]:
        """Check whether a target RGB color cluster appears within bbox."""
        x0, y0, x1, y1 = self.clamp_bbox(bbox)
        step = max(1, int(step))
        tr, tg, tb = target_rgb
        stride = self.width * 3
        buf = self.rgb

        matched = 0
        total = 0
        for y in range(y0, y1, step):
            row = y * stride
            for x in range(x0, x1, step):
                o = row + x * 3
                total += 1
                if (
                    abs(buf[o] - tr) <= tol
                    and abs(buf[o + 1] - tg) <= tol
                    and abs(buf[o + 2] - tb) <= tol
                ):
                    matched += 1

        return {
            "matched_pixels": matched,
            "total_pixels": total,
            "ratio": round(matched / total, 6) if total else 0.0,
            "present": matched >= min_pixels,
        }


def load_ppm(path: str | os.PathLike) -> FrameImage:
    """Load binary PPM (P6, maxval 255) into a FrameImage."""
    data = Path(path).read_bytes()
    idx = 0
    n = len(data)
    tokens = []
    while len(tokens) < 4 and idx < n:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx < n and data[idx : idx + 1] == b"#":
            nl = data.find(b"\n", idx)
            idx = n if nl < 0 else nl + 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n":
            idx += 1
        if idx > start:
            tokens.append(data[start:idx])
    if len(tokens) != 4 or tokens[0] != b"P6":
        raise ValueError(f"Unsupported or corrupt PPM header in {path}: {tokens!r}")
    w, h, maxval = int(tokens[1]), int(tokens[2]), int(tokens[3])
    if maxval != 255:
        raise ValueError(f"Unsupported PPM maxval {maxval} (expected 255) in {path}")
    # Single whitespace byte separates header from binary pixel data
    pixel_start = idx + 1
    expected = w * h * 3
    rgb = data[pixel_start : pixel_start + expected]
    if len(rgb) != expected:
        raise ValueError(f"Truncated PPM pixel data in {path}: got {len(rgb)}, expected {expected}")
    return FrameImage(w, h, rgb)


def _png_chunk(tag: bytes, payload: bytes) -> bytes:
    return (
        struct.pack(">I", len(payload))
        + tag
        + payload
        + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
    )


def write_png(img: FrameImage, path: str | os.PathLike, compress_level: int = 6) -> Path:
    """Write a FrameImage as a standard 8-bit RGB PNG."""
    out_path = Path(path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    stride = img.width * 3
    raw = b"".join(b"\x00" + img.rgb[y * stride : (y + 1) * stride] for y in range(img.height))
    ihdr = struct.pack(">IIBBBBB", img.width, img.height, 8, 2, 0, 0, 0)
    png_bytes = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(raw, compress_level))
        + _png_chunk(b"IEND", b"")
    )
    out_path.write_bytes(png_bytes)
    return out_path


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def load_png(path: str | os.PathLike) -> FrameImage:
    """Load an 8-bit RGB (color_type=2) or RGBA (color_type=6) non-interlaced PNG."""
    data = Path(path).read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError(f"Not a valid PNG signature: {path}")
    idx = 8
    w = h = bit_depth = color_type = interlace = None
    idat_parts = []
    while idx + 8 <= len(data):
        length, tag = struct.unpack(">I4s", data[idx : idx + 8])
        idx += 8
        payload = data[idx : idx + length]
        idx += length
        crc_got = struct.unpack(">I", data[idx : idx + 4])[0]
        idx += 4
        crc_exp = zlib.crc32(tag + payload) & 0xFFFFFFFF
        if crc_got != crc_exp:
            raise ValueError(f"PNG CRC mismatch in chunk {tag!r} of {path}")
        if tag == b"IHDR":
            w, h, bit_depth, color_type, _comp, _filt, interlace = struct.unpack(">IIBBBBB", payload)
        elif tag == b"IDAT":
            idat_parts.append(payload)
        elif tag == b"IEND":
            break

    if w is None or h is None:
        raise ValueError(f"Missing IHDR in {path}")
    if bit_depth != 8 or color_type not in (2, 6) or interlace != 0:
        raise ValueError(
            f"Unsupported PNG format in {path}: bit_depth={bit_depth} color_type={color_type} interlace={interlace}"
        )

    bpp = 3 if color_type == 2 else 4
    stride = w * bpp
    raw = zlib.decompress(b"".join(idat_parts))
    if len(raw) != h * (1 + stride):
        raise ValueError(f"Unexpected decompressed PNG size in {path}")

    prev = bytearray(stride)
    out_rgb = bytearray(w * h * 3)
    pos = 0
    for y in range(h):
        ftype = raw[pos]
        pos += 1
        row = bytearray(raw[pos : pos + stride])
        pos += stride
        if ftype == 0:
            pass
        elif ftype == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif ftype == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((left + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                up = prev[i]
                up_left = prev[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth(left, up, up_left)) & 0xFF
        else:
            raise ValueError(f"Unknown PNG filter type {ftype} in {path}")
        prev = row
        dst_row = y * w * 3
        if bpp == 3:
            out_rgb[dst_row : dst_row + w * 3] = row
        else:
            for x in range(w):
                s = x * 4
                d = dst_row + x * 3
                out_rgb[d] = row[s]
                out_rgb[d + 1] = row[s + 1]
                out_rgb[d + 2] = row[s + 2]

    return FrameImage(w, h, bytes(out_rgb))


def load_image(path: str | os.PathLike) -> FrameImage:
    p = Path(path)
    if p.suffix.lower() == ".ppm":
        return load_ppm(p)
    if p.suffix.lower() == ".png":
        return load_png(p)
    sig = p.read_bytes()[:8]
    if sig.startswith(b"\x89PNG"):
        return load_png(p)
    if sig.startswith(b"P6"):
        return load_ppm(p)
    raise ValueError(f"Unrecognized image format for {p}")


def ppm_to_png(ppm_path: str | os.PathLike, png_path: str | os.PathLike) -> FrameImage:
    img = load_ppm(ppm_path)
    write_png(img, png_path)
    return img


def write_checkpoint(
    img: FrameImage,
    png_path: str | os.PathLike,
    meta: Optional[Dict[str, object]] = None,
) -> Dict[str, object]:
    """Write PNG checkpoint and return summary metrics (optionally writing .json sidecar)."""
    out = write_png(img, png_path)
    stats = img.variance_and_non_blank()
    summary: Dict[str, object] = {
        "png": str(out),
        "width": img.width,
        "height": img.height,
        "crc32": f"0x{img.crc32():08x}",
        "mean_rgb": [round(c, 2) for c in img.mean_rgb(step=2)],
        **stats,
    }
    if meta:
        summary["meta"] = meta
        sidecar = out.with_suffix(".json")
        sidecar.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    return summary


def run_self_test() -> int:
    """Run deterministic synthetic unit tests on PPM/PNG I/O and visual assertions."""
    w, h = 64, 48
    # Build synthetic frame A: dark blue gradient + red 16x16 square at (10, 10)
    buf_a = bytearray(w * h * 3)
    for y in range(h):
        for x in range(w):
            o = (y * w + x) * 3
            if 10 <= x < 26 and 10 <= y < 26:
                buf_a[o : o + 3] = bytes((220, 40, 40))
            else:
                buf_a[o : o + 3] = bytes((20 + x, 30 + y, 100))

    # Build synthetic frame B: identical to A except green 16x16 square at (36, 16)
    buf_b = bytearray(buf_a)
    for y in range(16, 32):
        for x in range(36, 52):
            o = (y * w + x) * 3
            buf_b[o : o + 3] = bytes((30, 210, 60))

    # Build blank black frame
    buf_blank = bytes(w * h * 3)

    with tempfile.TemporaryDirectory(prefix="png_verify_test_") as td:
        tdir = Path(td)
        ppm_a = tdir / "a.ppm"
        png_a = tdir / "a.png"
        png_b = tdir / "b.png"
        ppm_a.write_bytes(f"P6\n# synthetic test\n{w} {h}\n255\n".encode("ascii") + bytes(buf_a))

        img_a_ppm = load_ppm(ppm_a)
        assert img_a_ppm.width == w and img_a_ppm.height == h
        write_png(img_a_ppm, png_a)
        img_a_png = load_png(png_a)
        assert img_a_ppm.crc32() == img_a_png.crc32(), "PPM -> PNG roundtrip CRC mismatch"

        img_b = FrameImage(w, h, bytes(buf_b))
        chk = write_checkpoint(img_b, png_b, meta={"checkpoint": "synthetic_b"})
        assert Path(chk["png"]).is_file()
        assert png_b.with_suffix(".json").is_file()
        assert load_image(png_b).crc32() == img_b.crc32()

        # Mean RGB on red square
        mr, mg, mb = img_a_png.mean_rgb((10, 10, 26, 26))
        assert (mr, mg, mb) == (220.0, 40.0, 40.0), f"mean_rgb mismatch: {(mr, mg, mb)}"

        # Variance & non-blank
        vb_a = img_a_png.variance_and_non_blank(step=1)
        assert vb_a["is_non_blank"] is True, f"expected non-blank: {vb_a}"
        vb_blank = FrameImage(w, h, buf_blank).variance_and_non_blank(step=1)
        assert vb_blank["is_non_blank"] is False, f"expected blank: {vb_blank}"

        # Diff ratio: identical == 0.0, modified == 256 / (64*48)
        d_same = img_a_png.diff_ratio(img_a_ppm)
        assert d_same["diff_pixels"] == 0 and d_same["diff_ratio"] == 0.0
        d_mod = img_a_png.diff_ratio(img_b)
        assert d_mod["diff_pixels"] == 256, f"expected 256 diff pixels, got {d_mod}"
        assert abs(d_mod["diff_ratio"] - (256.0 / (w * h))) < 1e-5

        # Color cluster presence
        cl_red = img_a_png.color_cluster_present((220, 40, 40), bbox=(0, 0, 32, 32), tol=5, min_pixels=200)
        assert cl_red["present"] is True and cl_red["matched_pixels"] == 256
        cl_green_in_a = img_a_png.color_cluster_present((30, 210, 60), tol=10, min_pixels=16)
        assert cl_green_in_a["present"] is False
        cl_green_in_b = img_b.color_cluster_present((30, 210, 60), tol=10, min_pixels=200)
        assert cl_green_in_b["present"] is True

    print("PNG_VERIFY_SELF_TEST PASS (roundtrip, mean_rgb, non_blank, diff_ratio, color_cluster, crc32)")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="EdenOS desktop E2E PNG/PPM visual verifier")
    ap.add_argument("--self-test", action="store_true", help="Run built-in unit self-tests")
    ap.add_argument("--inspect", metavar="IMAGE", help="Inspect a PPM or PNG image and print JSON metrics")
    ap.add_argument("--diff", nargs=2, metavar=("IMG_A", "IMG_B"), help="Compare two images and print JSON diff")
    args = ap.parse_args()

    if args.self_test:
        return run_self_test()
    if args.inspect:
        img = load_image(args.inspect)
        info = {
            "path": args.inspect,
            "width": img.width,
            "height": img.height,
            "crc32": f"0x{img.crc32():08x}",
            "mean_rgb": [round(c, 2) for c in img.mean_rgb(step=2)],
            **img.variance_and_non_blank(),
        }
        print(json.dumps(info, indent=2))
        return 0
    if args.diff:
        a = load_image(args.diff[0])
        b = load_image(args.diff[1])
        print(json.dumps(a.diff_ratio(b), indent=2))
        return 0
    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
