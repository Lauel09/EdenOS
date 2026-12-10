#!/usr/bin/env python3
"""Unit tests for the two-partition MBR packer (tools/image/disk.py)."""

from pathlib import Path
import struct
import sys
import tempfile
import unittest

TESTS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TESTS_DIR.parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools" / "image"))

import disk  # noqa: E402
import fat  # noqa: E402
import hfs  # noqa: E402
import verify  # noqa: E402


def make_volume_pair(tmp: Path):
    esp_dir = tmp / "esp"
    (esp_dir / "EFI" / "BOOT").mkdir(parents=True)
    loader = esp_dir / "EFI" / "BOOT" / "BOOTX64.EFI"
    loader.write_bytes(b"MZ" + b"\x00" * 510)

    esp = tmp / "esp.img"
    tree = fat.scan_tree(esp_dir)
    data, _ = fat.build_disk_image(
        tree, size_mb=8, gpt=False, epoch=1000000000)
    esp.write_bytes(data)

    root_dir = tmp / "root"
    root_dir.mkdir()
    (root_dir / "bin").mkdir()
    (root_dir / "bin" / "sh").write_bytes(b"#!/bin/sh\n")
    (root_dir / "private").mkdir()
    (root_dir / "private" / "etc").mkdir()
    (root_dir / "etc").symlink_to("private/etc")

    hfs_img = tmp / "root.hfs"
    hfs.write_hfs_image(hfs_img, root_dir, partition="none",
                       free_headroom_bytes=1 << 20)
    return esp, hfs_img


class TestDiskPacker(unittest.TestCase):
    def test_mbr_layout_and_round_trip(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            esp, root = make_volume_pair(tmp)
            out = tmp / "disk.img"
            info = disk.pack(esp, root, out)

            self.assertEqual(info["image_bytes"], out.stat().st_size)
            raw = out.read_bytes()
            parts = disk.parse_mbr(raw)
            types = [p["type"] for p in parts]
            self.assertIn(0x0B, types)       # FAT16 ESP
            self.assertIn(disk.APPLE_HFS_TYPE, types)
            self.assertEqual(struct.unpack_from("<H", raw, 510)[0], 0xAA55)

            hfs_part = next(p for p in parts if p["type"] == 0xAF)
            self.assertEqual(hfs_part["bootid"] & 0x7F, 0)
            self.assertTrue(hfs_part["start_lba"] >= 2048)

            result = disk.verify_disk(out)
            self.assertEqual(len(result["partitions"]), 2)
            hfs_part_info = next(p for p in result["partitions"]
                                 if p["type"] == "0xaf")
            self.assertEqual(hfs_part_info["start_lba"], 2048)
            esp = next(p for p in parts if p["type"] == 0x0B)
            self.assertIn("EFI/BOOT/BOOTX64.EFI",
                          [f["path"] for f in verify.verify_fat16(
                              raw[esp["offset"]:
                                  esp["offset"] + esp["size"]],
                              "ESP")["files"]])

            # hfs.py can verify the root slice of the combined disk directly.
            hsinfo = hfs.verify_hfs_image(out, slice_index=hfs_part["index"])
            self.assertTrue(hsinfo["has_mbr"])
            self.assertIn("/etc", hsinfo["entries"])

    def test_rejects_missing_root_slice(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            esp, root = make_volume_pair(tmp)
            out = tmp / "disk.img"
            disk.pack(esp, root, out)
            raw = bytearray(out.read_bytes())
            # Retype the 0xAF entry as unused.
            parts = disk.parse_mbr(bytes(raw))
            hfs_part = next(p for p in parts if p["type"] == 0xAF)
            struct.pack_into("B", raw, 446 + hfs_part["index"] * 16 + 4, 0x00)
            bad = tmp / "bad.img"
            bad.write_bytes(raw)
            with self.assertRaises(disk.DiskError):
                disk.verify_disk(bad)

    def test_build_mbr_rejects_invalid_geometry(self):
        with self.assertRaises(disk.DiskError):
            disk.build_mbr([{"type": 0xAF, "start_lba": 0, "sectors": 8}])


if __name__ == "__main__":
    unittest.main()
