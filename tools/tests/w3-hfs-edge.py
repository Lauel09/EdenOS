#!/usr/bin/env python3
"""W3 gate 2: HFS+ edge cases (fragmentation, hardlinks, symlinks, 10k names,
Unicode NFD) against Apple's fsck_hfs and the independent verifier.

Apple sources: BSD/sbin/fsck_hfs/dfalib/CatalogCheck.c,
Kernel/Extensions/hfs/core/FileExtentMapping.c, TN1150 (NFD name encoding).
"""

import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unicodedata
import unittest

TESTS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TESTS_DIR.parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools" / "image"))

import hfs  # noqa: E402


def stage_edge_tree(stage: Path):
    """Populate a staging tree and return {(NFD rel path): sha256}."""
    (stage / "many").mkdir(parents=True)
    (stage / "unicode").mkdir()
    expected = {}
    for i in range(10000):
        data = f"file-{i:05d}-payload\n".encode()
        (stage / "many" / f"f{i:05d}").write_bytes(data)
        expected[f"many/f{i:05d}"] = hashlib.sha256(data).hexdigest()
    for name, data in (("cafe\u0301.txt", b"nfd\n"), ("\u65e5\u672c\u8a9e.txt", b"jp\n")):
        (stage / "unicode" / name).write_bytes(data)
        expected[f"unicode/{name}"] = hashlib.sha256(data).hexdigest()
    # 200000 bytes => 49 blocks => fragment into 10 extents with N=10.
    big = bytes((i * 7) & 0xFF for i in range(200000))
    (stage / "data.bin").write_bytes(big)
    expected["data.bin"] = hashlib.sha256(big).hexdigest()
    os.symlink("data.bin", stage / "link.bin")
    os.link(stage / "data.bin", stage / "hard.bin")
    expected["hard.bin"] = hashlib.sha256(big).hexdigest()
    return expected


class TestHFSEdgeCases(unittest.TestCase):
    def test_fragmented_overflow_and_readback(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            stage = tmp / "stage"
            expected = stage_edge_tree(stage)
            img = tmp / "frag.img"
            hfs.write_hfs_image(
                img, stage, partition="mbr", volume_name="EDGE",
                free_headroom_bytes=8 << 20, force_fragments=10,
            )
            info = hfs.verify_hfs_image(img)
            self.assertEqual(info["file_count"], 10005)
            # The big file must have >8 extents: 8 inline + 2 overflow,
            # which requires at least one extents-overflow B-tree record.
            self.assertGreaterEqual(info["overflow_records"], 1,
                                    "fragmented file produced no overflow record")
            entries = info["entries"]
            bad = []
            for rel, want in expected.items():
                key = "/" + "/".join(unicodedata.normalize("NFD", p) for p in rel.split("/"))
                ent = entries.get(key)
                if ent is None or ent.data is None or \
                        hashlib.sha256(ent.data).hexdigest() != want:
                    bad.append(key)
            self.assertEqual(bad, [], f"checksum/readback failures: {bad[:5]}")
            self.assertTrue(entries["/link.bin"].is_symlink)
            self.assertEqual(entries["/link.bin"].data, b"data.bin")

    def test_fragmented_image_passes_apple_fsck(self):
        if not shutil.which("hdiutil") or not shutil.which("fsck_hfs"):
            self.skipTest("Apple fsck_hfs is macOS-only")
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            stage = tmp / "stage"
            stage_edge_tree(stage)
            img = tmp / "frag.img"
            hfs.write_hfs_image(
                img, stage, partition="mbr", volume_name="EDGE",
                free_headroom_bytes=8 << 20, force_fragments=10,
            )
            attach = subprocess.run(
                ["hdiutil", "attach", "-nomount",
                 "-imagekey", "diskimage-class=CRawDiskImage", str(img)],
                capture_output=True, text=True, check=True,
            ).stdout
            dev = None
            for line in attach.splitlines():
                if "Apple_HFS" in line:
                    dev = line.split()[0]
                    break
            try:
                self.assertIsNotNone(dev, "no Apple_HFS slice in hdiutil output")
                res = subprocess.run(
                    ["fsck_hfs", "-fn", dev], capture_output=True, text=True
                )
                self.assertIn("appears to be OK", res.stdout + res.stderr,
                              "Apple fsck_hfs did not accept fragmented image")
            finally:
                subprocess.run(["hdiutil", "detach", dev], capture_output=True)

    def test_non_fragmented_build_is_reproducible(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            stage = tmp / "stage"
            stage_edge_tree(stage)
            a = tmp / "a.img"
            b = tmp / "b.img"
            hfs.write_hfs_image(
                a, stage, partition="mbr", volume_name="EDGE",
                free_headroom_bytes=8 << 20,
            )
            hfs.write_hfs_image(
                b, stage, partition="mbr", volume_name="EDGE",
                free_headroom_bytes=8 << 20,
            )
            self.assertEqual(a.read_bytes(), b.read_bytes())


if __name__ == "__main__":
    unittest.main()
