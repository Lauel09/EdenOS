#!/usr/bin/env python3
"""Host-only parity cases for tools/image/disk against disk.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P6):
- FAT verifier failures: python leaks a VerifierError traceback (uncaught in
  disk.py); the proto port prints the one-line `disk: ESP: ...` form, rc 1.
  Compared via _run_both_fat (rc equal, proto line == python's error line).
- pack() parent mkdir: std.fs has no mkdir, so a build whose output parent
  does not exist fails in proto (python creates it); tested explicitly.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PY = sys.executable
PY_DISK = os.path.join(ROOT, "image", "disk.py")
PROTO_PKG = os.path.join(ROOT, "image", "disk")
sys.path.insert(0, os.path.join(ROOT, "image"))
sys.path.insert(0, HERE)

import disk as diskmod  # noqa: E402
import fat as fatmod  # noqa: E402
import test_disk  # noqa: E402


def _proto_bin():
    exe = os.environ.get("PROTO")
    if exe:
        return exe
    found = shutil.which("denim")
    if found:
        return found
    cand = os.path.expanduser("~/.local/bin/denim")
    if os.path.exists(cand):
        return cand
    raise unittest.SkipTest("denim compiler not found (set PROTO)")


USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hq"], ["-qh"], ["--bogus"],
    ["--bogus", "build"], ["-x"], ["--bogus=1"], ["-="], ["--"], ["--", "build"],
    ["build"], ["build", "-h"], ["build", "--help"], ["build", "--h"],
    ["build", "--esp", "x"], ["build", "--esp"],
    ["build", "--esp", "--hfs", "h", "-o", "o"],
    ["build", "--esp=e", "--hfs=h", "-o=o"],
    ["build", "--e", "e", "--hfs", "h", "-o", "o"],
    ["build", "--a", "8", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "abc", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "0x10", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba=-8", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "-8", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "extra", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["verify"], ["verify", "-h"], ["verify", "a", "b"], ["verify", "--json"],
    ["verify", "--json", "--json", "img"], ["verify", "img", "--json=x"],
    ["verify", "--j", "img"], ["verify", "--", "img"],
    ["build", "--", "--esp", "e"], ["bui"], ["BUILd"], ["--help", "build"],
    ["build", "-x"], ["build", "-o"],
    ["build", "-oh", "--esp", "e", "--hfs", "h"],
    ["build", "-o=h", "--esp", "e", "--hfs", "h"],
    ["verify", "-"], ["build", "--esp", "e", "--hfs", "h", "-o", "o", "--align-lba"],
    ["build", "--esp", "e", "--hfs", "h", "-o", "o", "--bogus"],
    ["verify", "img", "extra"], ["-h", "build"], ["build", "-h", "extra"],
    ["build", "--esp", "e", "--hfs", "h", "-o", "o", "-h"],
    ["bogus", "-h"], ["bogus", "--bogus"], ["--bogus", "-h"],
    ["--bogus", "boguscmd"],
    ["--bogus", "build", "--esp", "e", "--hfs", "h", "-o", "o", "extra1"],
    ["--bogus=1", "build", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--bogus", "-h"], ["build", "-hx"], ["build", "-xh"], ["-hx"],
    ["verify", "-hx", "img"], ["build", "--output"],
    ["build", "--output=", "--esp", "e", "--hfs", "h"],
    ["build", "--esp=", "--hfs", "h", "--output", "o"],
    ["build", "-o=", "--esp", "e", "--hfs", "h"],
    ["build", "--align-lba=", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "1_6", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", " 16", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "+16", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--esp", "--", "h", "-o", "o"], ["verif"], ["buildx"], ["b"],
    ["v"], ["verifyy"], ["buildd"], ["verifi"], ["buil"],
    ["build", "--esp", "e", "--esp", "e2", "--hfs", "h", "-o", "o"],
    ["verify", "--json=true", "img"], ["build", "--help=x"], ["--help=x"],
    ["build", "-h=x"], ["--", "-h"], ["verify", "--", "-h"],
    ["build", "--esp", "-", "--hfs", "h", "-o", "o"],
    ["build", "--esp", "-8", "--hfs", "h", "-o", "o"], ["-8"], ["build", "-8"],
    ["build", "-="], ["verify", "-="], ["verify", "img", "--"],
    ["verify", "img", "--json", "--"], ["verify", "--", "img", "--"],
    ["build", "--esp", "e", "--hfs", "h", "-o", "o", "--"],
    ["build", "--esp", "e", "--hfs", "h", "-o", "o", "--", "x"], [""],
    ["verify", ""], ["build", "-ho", "x", "--esp", "e", "--hfs", "h"],
    ["build", "-ho"], ["build", "-oh"], ["verify", "-h=x"], ["-h=x"],
    ["build", "--output", "--help"], ["verify", "--json", "--help"],
    ["build", "--esp", "-h", "--hfs", "h", "-o", "o"],
    ["build", "--esp", "-8x", "--hfs", "h", "-o", "o"],
    ["verify", "--json=", "img"],
    ["build", "--align-lba", "8_", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "_8", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["verify", "-", "--"],
    ["build", "--esp", "e", "--hfs", "h", "-o", "o", "--align-lba", "--"],
    ["--="], ["build", "--="], ["verify", "--="], ["--=x"], ["build", "--=x"],
    ["--", "build", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["--", "verify", "--json", "img"],
    ["build", "--align-lba", "999999999999999999999", "--esp", "e", "--hfs", "h", "-o", "o"],
    ["build", "--align-lba", "-999999999999999999999", "--esp", "e", "--hfs", "h", "-o", "o"],
]


class DiskProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "disk-proto")
        subprocess.run([_proto_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.root = Path(cls.tmp.name)
        cls.esp, cls.hfs = test_disk.make_volume_pair(cls.root / "pair")
        cls.esp_p = cls.root / "pair" / "esp.img"
        cls.hfs_p = cls.root / "pair" / "root.hfs"
        cls.disk = cls.root / "pair" / "disk.img"
        subprocess.run([PY, PY_DISK, "build", "--esp", str(cls.esp_p),
                        "--hfs", str(cls.hfs_p), "-o", str(cls.disk)],
                       check=True, capture_output=True)
        cls.raw = cls.disk.read_bytes()
        cls.parts = diskmod.parse_mbr(cls.raw)
        cls.esp_part = next(p for p in cls.parts if p["type"] == 0x0B)
        cls.hfs_part = next(p for p in cls.parts if p["type"] == 0xAF)
        cls.counter = 0

    def _run_both(self, args, cwd=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_DISK] + args, capture_output=True,
                           text=True, cwd=cwd)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        return a

    def _run_both_fat(self, args, msg):
        a = subprocess.run([PY, PY_DISK] + args, capture_output=True,
                           text=True, cwd=self.tmp.name)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=self.tmp.name)
        self.assertEqual(a.returncode, 1, args)
        self.assertEqual((b.returncode, b.stdout), (1, ""), args)
        self.assertTrue(a.stderr.endswith("verify.VerifierError: %s\n" % msg),
                        (args, a.stderr))
        self.assertEqual(b.stderr, "disk: %s\n" % msg, args)

    def test_root_volume_over_2gib(self):
        # Desktop images are this big.  One write() cannot take the volume, and
        # its size does not fit in 31 bits.
        size = (2 << 30) + (4 << 20)
        big = self.root / "big.hfs"
        out = self.root / "big.img"
        self.addCleanup(lambda: [f.unlink() for f in (big, out) if f.exists()])
        with open(big, "wb") as f:
            f.truncate(size)
            f.seek(size - 4)
            f.write(b"tail")
        r = subprocess.run([self.bin, "build", "--esp", str(self.esp_p),
                            "--hfs", str(big), "-o", str(out)],
                           capture_output=True, text=True)
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        self.assertIn("(%d bytes" % out.stat().st_size, r.stdout)
        with open(out, "rb") as f:
            parts = diskmod.parse_mbr(f.read(512))
            hfs = next(p for p in parts if p["type"] == 0xAF)
            self.assertEqual(hfs["size"], size)
            f.seek(hfs["offset"] + size - 4)
            self.assertEqual(f.read(4), b"tail")

    def _write(self, name, data):
        self.counter += 1
        path = Path(self.tmp.name) / ("c%d-%s" % (self.counter, name))
        path.write_bytes(bytes(data))
        return str(path)

    def _mut(self, fn):
        raw = bytearray(self.raw)
        fn(raw)
        return self._write("mut.img", raw)

    def _vh_edit(self, raw, off, fmt, value):
        po = self.hfs_part["offset"]
        psz = self.hfs_part["size"]
        struct.pack_into(fmt, raw, po + 1024 + off, value)
        struct.pack_into(fmt, raw, po + psz - 1024 + off, value)

    def test_usage_sweep(self):
        for args in USAGE_CASES:
            self._run_both(list(args))

    def test_build_byte_identical_and_verify(self):
        for align in (None, "8", "2048", "4096", "16"):
            da = Path(self.tmp.name) / "ba"
            db = Path(self.tmp.name) / "bb"
            da.mkdir(exist_ok=True)
            db.mkdir(exist_ok=True)
            extra = [] if align is None else ["--align-lba", align]
            a = subprocess.run([PY, PY_DISK, "build", "--esp",
                                str(self.esp_p), "--hfs", str(self.hfs_p),
                                "-o", "disk.img"] + extra,
                               capture_output=True, text=True, cwd=str(da))
            b = subprocess.run([self.bin, "build", "--esp", str(self.esp_p),
                                "--hfs", str(self.hfs_p), "-o", "disk.img"] + extra,
                               capture_output=True, text=True, cwd=str(db))
            self.assertEqual((a.returncode, a.stdout, a.stderr),
                             (b.returncode, b.stdout, b.stderr), align)
            with open(da / "disk.img", "rb") as fh:
                da_data = fh.read()
            with open(db / "disk.img", "rb") as fh:
                db_data = fh.read()
            self.assertEqual(da_data, db_data, align)
            self._run_both(["verify", str(da / "disk.img")])
            ja = subprocess.run([PY, PY_DISK, "verify", "--json",
                                 str(da / "disk.img")], capture_output=True,
                                text=True)
            jb = subprocess.run([self.bin, "verify", "--json",
                                 str(da / "disk.img")], capture_output=True,
                                text=True)
            self.assertEqual((ja.returncode, ja.stdout, ja.stderr),
                             (jb.returncode, jb.stdout, jb.stderr), align)

    def test_build_tiny_and_align16(self):
        te = self._write("te.img", b"\0" * 512)
        th = self._write("th.img", b"\0" * 512)
        for align in ("8", "16", "2048"):
            oa = os.path.join(self.tmp.name, "ta.img")
            ob = os.path.join(self.tmp.name, "tb.img")
            a = subprocess.run([PY, PY_DISK, "build", "--esp", te, "--hfs",
                                th, "-o", oa, "--align-lba", align],
                               capture_output=True, text=True)
            b = subprocess.run([self.bin, "build", "--esp", te, "--hfs", th,
                                "-o", ob, "--align-lba", align],
                               capture_output=True, text=True)
            self.assertEqual(a.returncode, 0)
            self.assertEqual((a.returncode, a.stderr), (b.returncode, b.stderr))
            self.assertEqual(a.stdout.replace(oa, "OUT"), b.stdout.replace(ob, "OUT"))
            with open(oa, "rb") as fh:
                da = fh.read()
            with open(ob, "rb") as fh:
                db = fh.read()
            self.assertEqual(da, db)

    def test_build_errors(self):
        te = self._write("te.img", b"\0" * 512)
        th = self._write("th.img", b"\0" * 512)
        e0 = self._write("e0.img", b"")
        e1 = self._write("e1.img", b"x" * 100)
        out = os.path.join(self.tmp.name, "x.img")
        self._run_both(["build", "--esp", "/nonexistent/esp.img", "--hfs", th, "-o", out])
        self._run_both(["build", "--esp", te, "--hfs", "/nonexistent/h.img", "-o", out])
        self._run_both(["build", "--esp", e0, "--hfs", th, "-o", out])
        self._run_both(["build", "--esp", te, "--hfs", e0, "-o", out])
        self._run_both(["build", "--esp", e1, "--hfs", th, "-o", out])
        self._run_both(["build", "--esp", te, "--hfs", e1, "-o", out])
        for al in ("0", "7", "-8", "9", "-16"):
            self._run_both(["build", "--esp", te, "--hfs", th, "-o", out,
                            "--align-lba", al])
        self._run_both(["build", "--esp", self.tmp.name, "--hfs", th, "-o", out])
        self._run_both(["build", "--esp", te, "--hfs", th, "-o", self.tmp.name])
        longp = os.path.join(self.tmp.name, "a" * 300 + ".img")
        self._run_both(["build", "--esp", longp, "--hfs", th, "-o", out])

    def test_build_mkdir_divergence(self):
        te = self._write("te.img", b"\0" * 512)
        th = self._write("th.img", b"\0" * 512)
        nested = os.path.join(self.tmp.name, "new", "dir", "x.img")
        a = subprocess.run([PY, PY_DISK, "build", "--esp", te, "--hfs", th,
                            "-o", nested], capture_output=True, text=True)
        self.assertEqual(a.returncode, 0)
        self.assertTrue(os.path.exists(nested))
        shutil.rmtree(os.path.join(self.tmp.name, "new"))
        b = subprocess.run([self.bin, "build", "--esp", te, "--hfs", th,
                            "-o", nested], capture_output=True, text=True)
        self.assertEqual(b.returncode, 1)
        self.assertFalse(os.path.exists(nested))

    def test_verify_mbr_errors(self):
        e = self.esp_part
        h = self.hfs_part
        eo = e["offset"]
        self._run_both(["verify", "/nonexistent/d.img"])
        self._run_both(["verify", self.tmp.name])
        self._run_both(["verify", self._write("v0.img", b"")])
        self._run_both(["verify", self._write("v1.img", b"\0" * 512)])
        m = bytearray(self.raw)
        m[446 + h["index"] * 16 + 4] = 0
        self._run_both(["verify", self._write("m1.img", m)])
        m = bytearray(self.raw)
        m[446 + e["index"] * 16 + 4] = 0
        self._run_both(["verify", self._write("m2.img", m)])
        m = bytearray(self.raw)
        m[446 + e["index"] * 16 + 4] = 0x06
        self._run_both(["verify", self._write("m3.img", m)])
        m = bytearray(self.raw)
        m[446 + e["index"] * 16 + 4] = 0x07
        self._run_both(["verify", self._write("m4.img", m)])
        m = bytearray(self.raw)
        m[446 + h["index"] * 16] = 0x01
        self._run_both(["verify", self._write("m5.img", m)])
        m = bytearray(self.raw)
        struct.pack_into("<I", m, 446 + h["index"] * 16 + 8, 999999999)
        self._run_both(["verify", self._write("m6.img", m)])
        m = bytearray(self.raw)
        struct.pack_into("<I", m, 446 + e["index"] * 16 + 8, 999999999)
        self._run_both(["verify", self._write("m7.img", m)])
        m = bytearray(self.raw)
        m[510] = 0
        m[511] = 0
        self._run_both(["verify", self._write("m8.img", m)])
        self._run_both(["verify", self._write("m9.img", self.raw + b"x" * 100)])
        m = bytearray(self.raw)
        m[446 + h["index"] * 16 + 4] = 0xEF
        self._run_both(["verify", self._write("m10.img", m)])

    def _fat_layout(self, raw):
        eo = self.esp_part["offset"]
        bps = struct.unpack_from("<H", raw, eo + 11)[0]
        spc = raw[eo + 13]
        reserved = struct.unpack_from("<H", raw, eo + 14)[0]
        nfats = raw[eo + 16]
        root_entries = struct.unpack_from("<H", raw, eo + 17)[0]
        fat_sectors = struct.unpack_from("<H", raw, eo + 22)[0]
        root_sectors = (root_entries * 32 + 511) // 512
        data_start = reserved + nfats * fat_sectors + root_sectors
        return {"eo": eo, "bps": bps, "spc": spc, "reserved": reserved,
                "nfats": nfats, "root_entries": root_entries,
                "fat_sectors": fat_sectors, "root_sectors": root_sectors,
                "data_start": data_start,
                "fat_off": eo + reserved * bps,
                "root_off": eo + (reserved + nfats * fat_sectors) * bps}

    def _find_short(self, raw, region_off, region_len, name11):
        for pos in range(region_off, region_off + region_len - 31, 32):
            if raw[pos:pos + 11] == name11:
                return pos
        return -1

    def test_verify_fat_errors(self):
        lay = self._fat_layout(self.raw)
        eo = lay["eo"]
        cases = []

        def add(name, fn, msg):
            m = bytearray(self.raw)
            fn(m)
            cases.append((name, ("ESP: " + msg) if not msg.startswith("ESP") else msg, m))

        add("sig", lambda m: m.__setitem__(eo + 510, 0),
            "ESP: boot sector does not end with 0x55AA")
        add("bps", lambda m: struct.pack_into("<H", m, eo + 11, 1024),
            "ESP: bytes per sector is 1024, expected 512")
        add("spc", lambda m: m.__setitem__(eo + 13, 3),
            "ESP: sectors per cluster 3 is not a power of two")
        add("spc0", lambda m: m.__setitem__(eo + 13, 0),
            "ESP: sectors per cluster 0 is not a power of two")
        add("total0", lambda m: (struct.pack_into("<H", m, eo + 19, 0),
                                 struct.pack_into("<I", m, eo + 32, 0)),
            "ESP: total sector count is zero")
        add("totalbig", lambda m: struct.pack_into("<H", m, eo + 19, 60000),
            "ESP: filesystem claims 60000 sectors but the partition holds %d"
            % (self.esp_part["size"] // 512))
        add("reserved0", lambda m: struct.pack_into("<H", m, eo + 14, 0),
            "ESP: reserved/FAT counts are zero")
        add("nfats0", lambda m: m.__setitem__(eo + 16, 0),
            "ESP: reserved/FAT counts are zero")
        add("fatsec0", lambda m: struct.pack_into("<H", m, eo + 22, 0),
            "ESP: reserved/FAT counts are zero")
        add("clusters", lambda m: struct.pack_into("<H", m, eo + 19, 3000),
            "ESP: -%d clusters is not a legal FAT16 count (4085..65524)"
            % (lay["data_start"] - 3000 + lay["spc"] - 1))
        for name, msg, m in cases:
            if name == "clusters":
                continue
            self._run_both_fat(["verify", self._write(name + ".img", m)], msg)
        total = struct.unpack_from("<H", self.raw, eo + 19)[0]
        clusters = (total - lay["data_start"]) // lay["spc"]
        self.assertTrue(4085 <= clusters <= 65524)
        m = bytearray(self.raw)
        struct.pack_into("<H", m, eo + 19, lay["data_start"] + 100)
        neg_clusters = (lay["data_start"] + 100 - lay["data_start"]) // lay["spc"]
        self._run_both_fat(["verify", self._write("cl2.img", m)],
                           "ESP: %d clusters is not a legal FAT16 count (4085..65524)"
                           % neg_clusters)
        m = bytearray(self.raw)
        struct.pack_into("<H", m, eo + 19, 1000)
        neg2 = (1000 - lay["data_start"]) // lay["spc"]
        self._run_both_fat(["verify", self._write("cl3.img", m)],
                           "ESP: %d clusters is not a legal FAT16 count (4085..65524)"
                           % neg2)
        efi_pos = self._find_short(m, lay["root_off"],
                                   lay["root_sectors"] * 512, b"EFI        ")
        self.assertGreaterEqual(efi_pos, 0)
        efi_cluster = struct.unpack_from("<H", m, efi_pos + 26)[0]
        m = bytearray(self.raw)
        struct.pack_into("<H", m, lay["fat_off"] + efi_cluster * 2, 0)
        self._run_both_fat(["verify", self._write("chainfree.img", m)],
                           "EFI: cluster chain hits a free/bad cluster 0x0")
        m = bytearray(self.raw)
        struct.pack_into("<H", m, lay["fat_off"] + efi_cluster * 2, efi_cluster)
        self._run_both_fat(["verify", self._write("chainloop.img", m)],
                           "EFI: directory cluster chain loops")

    def test_verify_esp_variants(self):
        def build_esp(name, files):
            d = Path(self.tmp.name) / name
            for rel, data in files.items():
                p = d / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(data)
            tree = fatmod.scan_tree(d)
            data, _ = fatmod.build_disk_image(tree, size_mb=8, gpt=False,
                                              epoch=1000000000)
            ep = Path(self.tmp.name) / (name + ".img")
            ep.write_bytes(data)
            return str(ep)

        aa = build_esp("espaa", {"EFI/BOOT/BOOTAA64.EFI": b"MZ" + b"\0" * 510})
        self._run_both(["build", "--esp", aa, "--hfs", str(self.hfs_p),
                        "-o", os.path.join(self.tmp.name, "daa.img")])
        self._run_both(["verify", os.path.join(self.tmp.name, "daa.img")])
        noboot = build_esp("espnb", {"EFI/README.TXT": b"hi\n",
                                     "long file name here.txt": b"x" * 100})
        outp = os.path.join(self.tmp.name, "dnb.img")
        self._run_both(["build", "--esp", noboot, "--hfs", str(self.hfs_p),
                        "-o", outp])
        self._run_both(["verify", outp])
        big = build_esp("espbig", {"EFI/BOOT/BOOTX64.EFI": b"MZ" + b"\0" * 8190,
                                   "EFI/BOOT/notes on the loader.txt": b"n" * 10})
        outp2 = os.path.join(self.tmp.name, "dbig.img")
        self._run_both(["build", "--esp", big, "--hfs", str(self.hfs_p),
                        "-o", outp2])
        self._run_both(["verify", outp2])
        self._run_both(["verify", "--json", outp2])

    def test_verify_hfs_errors(self):
        po = self.hfs_part["offset"]
        psz = self.hfs_part["size"]

        def case(name, fn):
            m = bytearray(self.raw)
            fn(m)
            self._run_both(["verify", self._write(name + ".img", m)])

        case("vhpri", lambda m: m.__setitem__(po + 1024, 0x58))
        case("vhalt", lambda m: m.__setitem__(po + psz - 1024, 0x58))

        def bothsig(m):
            m[po + 1024] = 0x58
            m[po + psz - 1024] = 0x58
        case("vhsig", bothsig)
        case("vhver", lambda m: self._vh_edit(m, 2, ">H", 9))
        case("vhjib", lambda m: (self._vh_edit(m, 12, ">I", 0),
                                 self._vh_edit(m, 4, ">I",
                                               struct.unpack_from(">I", m, po + 1024 + 4)[0] & ~0x100)))
        case("vhbs", lambda m: self._vh_edit(m, 40, ">I", 1000))
        case("vhtb", lambda m: self._vh_edit(
            m, 44, ">I", struct.unpack_from(">I", m, po + 1024 + 44)[0] + 1))
        case("vhfree", lambda m: self._vh_edit(
            m, 48, ">I", struct.unpack_from(">I", m, po + 1024 + 48)[0] + 1))
        case("vhfc", lambda m: self._vh_edit(
            m, 36, ">I", struct.unpack_from(">I", m, po + 1024 + 36)[0] + 1))
        case("vhfilec", lambda m: self._vh_edit(
            m, 32, ">I", struct.unpack_from(">I", m, po + 1024 + 32)[0] + 1))

        vh = self.raw[po + 1024:po + 1024 + 512]
        alloc_sb = struct.unpack_from(">I", vh, 112 + 16)[0]
        block_size = struct.unpack_from(">I", vh, 40)[0]

        def clearbit0(m):
            m[po + alloc_sb * block_size] &= 0x7F
        case("bitmap0", clearbit0)
        cat_sb = struct.unpack_from(">I", vh, 272 + 16)[0]

        def catkind(m):
            m[po + cat_sb * block_size + 8] = 9
        case("catkind", catkind)

        hdr = po + cat_sb * block_size
        node_size = struct.unpack_from(">H", self.raw, hdr + 14 + 18)[0]
        first_leaf = struct.unpack_from(">I", self.raw, hdr + 14 + 10)[0]
        leaf_base = hdr + first_leaf * node_size
        off0 = struct.unpack_from(">H", self.raw,
                                  leaf_base + node_size - 2)[0]
        rec0 = leaf_base + off0
        klen0 = struct.unpack_from(">H", self.raw, rec0)[0]

        def badklen(m):
            struct.pack_into(">H", m, rec0, klen0 + 2)
        case("klen", badklen)

        def badtype(m):
            struct.pack_into(">h", m, rec0 + 2 + klen0, 99)
        case("rtype", badtype)

        def badthread(m):
            struct.pack_into(">I", m, rec0 + 2 + klen0 + 4, 999)
        case("thread", badthread)

        def baddirattrs(m):
            struct.pack_into(">I", m, po + 1024 + 4 + 0, 0)
            struct.pack_into(">I", m, po + psz - 1024 + 4, 0)
            struct.pack_into(">I", m, po + 1024 + 12, 0)
            struct.pack_into(">I", m, po + psz - 1024 + 12, 0)
        case("attrs", baddirattrs)

    def test_json_and_names(self):
        bad = os.path.join(os.fsencode(self.tmp.name), b"no\xffdisk.img")
        a = subprocess.run([os.fsencode(PY), os.fsencode(PY_DISK),
                            b"verify", bad], capture_output=True)
        b = subprocess.run([os.fsencode(self.bin), b"verify", bad],
                           capture_output=True)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        te = self._write("te.img", b"\0" * 512)
        th = self._write("th.img", b"\0" * 512)
        outraw = os.fsencode(self.tmp.name) + b"/out\xff.img"
        a = subprocess.run([os.fsencode(PY), os.fsencode(PY_DISK), b"build",
                            b"--esp", os.fsencode(te), b"--hfs",
                            os.fsencode(th), b"-o", outraw],
                           capture_output=True)
        b = subprocess.run([os.fsencode(self.bin), b"build", b"--esp",
                            os.fsencode(te), b"--hfs", os.fsencode(th),
                            b"-o", outraw], capture_output=True)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        self.assertEqual(a.returncode, 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
