#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Host unit tests for tools/image/disk.py chunked I/O (P2-LIVE-32)."""

from __future__ import annotations

import builtins
import errno
import io
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import disk


class _BoundedWriteFile:
    """File proxy that raises EIO if any single write exceeds ``max_write``."""

    def __init__(self, inner, max_write: int):
        self._inner = inner
        self._max_write = max_write
        self.max_seen = 0
        self.write_calls = 0

    def write(self, data):
        n = len(data)
        self.write_calls += 1
        if n > self.max_seen:
            self.max_seen = n
        if n > self._max_write:
            raise OSError(errno.EIO, os.strerror(errno.EIO))
        return self._inner.write(data)

    def __enter__(self):
        self._inner.__enter__()
        return self

    def __exit__(self, *args):
        return self._inner.__exit__(*args)

    def __getattr__(self, name):
        return getattr(self._inner, name)


class DiskChunkedWriteTests(unittest.TestCase):
    def test_default_chunk_size_below_int_max(self) -> None:
        self.assertEqual(disk.CHUNK_BYTES, 16 * 1024 * 1024)
        self.assertLess(disk.CHUNK_BYTES, 0x7FFFFFFF)

    def test_pack_chunked_matches_reference_and_respects_write_limit(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            td = Path(tmp)
            # Non-aligned sector count (37 sectors = 18944 B) to exercise
            # trailing zero-padding between HFS and ESP as well as multi-chunk
            # copies of both payloads.
            hfs_data = bytes((i * 31 + 7) & 0xFF for i in range(37 * disk.SECTOR))
            esp_data = bytes((i * 17 + 3) & 0xFF for i in range(19 * disk.SECTOR))
            hfs_path = td / "root.hfs"
            esp_path = td / "esp.img"
            out_chunked = td / "chunked.img"
            out_large = td / "large.img"
            hfs_path.write_bytes(hfs_data)
            esp_path.write_bytes(esp_data)

            chunk = 4096
            align_lba = 32  # 16 KiB -> forces multi-chunk zero padding too
            real_open = builtins.open
            proxies: list[_BoundedWriteFile] = []

            def guarded_open(path, mode="r", *args, **kwargs):
                fh = real_open(path, mode, *args, **kwargs)
                if "w" in mode and Path(path) == out_chunked:
                    proxy = _BoundedWriteFile(fh, max_write=chunk)
                    proxies.append(proxy)
                    return proxy
                return fh

            with mock.patch("builtins.open", side_effect=guarded_open):
                info = disk.pack(esp_path, hfs_path, out_chunked,
                                 align_lba=align_lba, chunk_size=chunk)

            self.assertEqual(len(proxies), 1)
            self.assertLessEqual(proxies[0].max_seen, chunk)
            self.assertGreater(proxies[0].write_calls, 10)

            info_large = disk.pack(esp_path, hfs_path, out_large,
                                   align_lba=align_lba)
            self.assertEqual(info["sectors"], info_large["sectors"])
            self.assertEqual(info["image_bytes"], info_large["image_bytes"])
            self.assertEqual(out_chunked.read_bytes(), out_large.read_bytes())

            packed = out_chunked.read_bytes()
            parts = disk.parse_mbr(packed[:disk.SECTOR])
            hfs_part, esp_part = parts[0], parts[1]
            self.assertEqual(hfs_part["type"], disk.APPLE_HFS_TYPE)
            self.assertEqual(esp_part["type"], 0x0B)
            self.assertEqual(
                packed[hfs_part["offset"]:hfs_part["offset"] + hfs_part["size"]],
                hfs_data,
            )
            self.assertEqual(
                packed[esp_part["offset"]:esp_part["offset"] + esp_part["size"]],
                esp_data,
            )

    def test_write_zeros_and_read_exact_chunked(self) -> None:
        buf = io.BytesIO()
        disk._write_zeros(buf, 10000, chunk_size=1024)
        self.assertEqual(buf.getvalue(), b"\x00" * 10000)

        src = io.BytesIO(bytes(range(256)) * 40)
        got = disk._read_exact(src, 256 * 40, chunk_size=777)
        self.assertEqual(got, src.getvalue())

        with self.assertRaises(disk.DiskError):
            disk._read_exact(io.BytesIO(b"short"), 10, chunk_size=4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
