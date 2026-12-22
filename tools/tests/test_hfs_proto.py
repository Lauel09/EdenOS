#!/usr/bin/env python3
"""Host-only parity cases for tools/image/hfs against hfs.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P9):
- Python tracebacks (HFSFormatError/OSError/OverflowError) become one-line
  `hfs: ...` rc 1.
- No std mkdir: output parent directories are not created (python does).
- lstat/readlink come from /usr/bin/stat + /usr/bin/readlink via std.proc
  (BSD stat, macOS build host); if unavailable, modes fall back to defaults
  and symlinks cannot be staged.
- Magnitudes saturate (u64 parse, i32 geometry); volumes over ~2 GiB are
  refused with the Python OverflowError text.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PY = sys.executable
PY_HFS = os.path.join(ROOT, "image", "hfs.py")
PROTO_PKG = os.path.join(ROOT, "image", "hfs")

USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hx"], ["-xh"], ["-h=x"],
    ["--help=foo"], ["--help="], ["--bogus"], ["--bogus", "-h"],
    ["--bogus", "build"], ["-x"], ["--versio"], ["--bogus=1"], ["-="],
    ["--="], ["--=x"], ["--"], ["--", "build"], ["--", "verify"],
    ["--", "-h"], ["--", "--help"], ["--", "--"], ["--", "--", "build"],
    ["-h", "build"], ["buil"], ["verif"], ["buildx"], ["verify2"],
    ["buld"], ["verifi"], ["buildverify"], ["b"], ["v"], [""], ["-1"], ["-"],
    ["build"], ["build", "-h"], ["build", "--help"], ["build", "--h"],
    ["build", "--he"], ["build", "-o", "out.img", "--h"],
    ["build", "-o"], ["build", "--output"], ["build", "-oout.img"], ["build", "-o=out.img"],
    ["build", "--output=out.img"], ["build", "--out", "out.img"],
    ["build", "--o", "out.img"], ["build", "-o", "out.img", "--root"],
    ["build", "-o", "out.img", "--label"], ["build", "-o", "out.img", "--size"],
    ["build", "-o", "out.img", "--free-mb"], ["build", "-o", "out.img",
     "--force-fragments"], ["build", "-o", "out.img", "--partition"],
    ["build", "-o", "out.img", "--partition", "bogus"],
    ["build", "-o", "out.img", "--partition", "mb"],
    ["build", "-o", "out.img", "--partition", "non"],
    ["build", "-o", "out.img", "--partition", "m"],
    ["build", "-o", "out.img", "--partition", ""],
    ["build", "-o", "out.img", "--partition=MBR"],
    ["build", "-o", "out.img", "--size", "abc"],
    ["build", "-o", "out.img", "--size", "1.5"],
    ["build", "-o", "out.img", "--size", "0x10"],
    ["build", "-o", "out.img", "--free-mb", "x"],
    ["build", "-o", "out.img", "--force-fragments", "x"],
    ["build", "-o", "out.img", "--hfsplus=y"],
    ["build", "-o", "out.img", "--hfsplus="],
    ["build", "-o", "out.img", "--siz", "8388608"], ["build", "-o", "out.img",
     "--free", "5"], ["build", "-o", "out.img", "--f", "5"],
    ["build", "-o", "out.img", "--fo", "5"], ["build", "-o", "out.img",
     "--fr", "5"], ["build", "-o", "out.img", "--force", "5"],
    ["build", "-o", "out.img", "--hfs"], ["build", "-o", "out.img",
     "--hfsplu"], ["build", "-o", "out.img", "--bogus"],
    ["build", "-o", "out.img", "extra"], ["build", "extra", "-o", "out.img"],
    ["build", "-o", "out.img", "-hx"], ["build", "-o", "out.img", "-xh"],
    ["build", "-ho", "out.img"], ["build", "-oh"], ["build", "-o", "out.img",
     "-=x"], ["build", "-o", "out.img", "--="], ["build", "-o", "out.img",
     "---"], ["build", "-o", "out.img", "--help=x"],
    ["build", "-o", "out.img", "-1"], ["build", "-o", "out.img", "-"],
    ["build", "-o", "out.img", "--", "extra"],
    ["build", "-o", "out.img", "--"], ["build", "-o", "out.img", "--", "--"],
    ["build", "--", "-o", "out.img"], ["build", "--"],
    ["verify"], ["verify", "-h"], ["verify", "--help"], ["verify", "--h"],
    ["verify", "img", "extra"], ["verify", "--slice"], ["verify", "img",
     "--slice", "x"], ["verify", "img", "--slice", "1.5"],
    ["verify", "-o", "x"], ["verify", "--bogus", "img"],
    ["verify", "img", "--bogus"], ["verify", "-hx"], ["verify", "-xh"],
    ["verify", "-h=x"], ["verify", "--help=x"], ["verify", "img", "-=x"],
    ["verify", "---"], ["verify", "--"], 
    ["verify", "img", "--", "y"], ["verify", "--", "img", "y"],
    ["bogus", "-h"], ["bogus", "--bogus"], ["-o", "x"], ["build", "=x"],
    ["build", "-o", "out.img", "--size", "--help"],
    ["build", "-o", "out.img", "--size", "--bogus"],
    ["build", "-o", "out.img", "--label", "--root"],
    ["build", "-o", "out.img", "--root", "-h"],
]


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


class HfsProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "hfs-proto")
        subprocess.run([_proto_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        root = Path(cls.tmp.name)

        def tree(name):
            p = root / name
            p.mkdir(parents=True)
            return p

        cls.empty = tree("empty")
        cls.single = tree("single")
        (cls.single / "hello.txt").write_bytes(b"hello world\n")
        cls.nested = tree("nested")
        (cls.nested / "a").mkdir()
        (cls.nested / "a" / "b.txt").write_bytes(b"B" * 3000)
        (cls.nested / "z.bin").write_bytes(bytes(range(256)) * 20)
        (cls.nested / "a" / "deep").mkdir()
        (cls.nested / "a" / "deep" / "x").write_bytes(b"")
        (cls.nested / "emptyfile").write_bytes(b"")
        (cls.nested / "exact.bin").write_bytes(b"E" * 4096)
        (cls.nested / "emptydir").mkdir()
        cls.many = tree("many")
        for i in range(150):
            (cls.many / ("f%03d.dat" % i)).write_bytes(b"x" * (i % 7))
        cls.links = tree("links")
        (cls.links / "real.txt").write_bytes(b"R" * 100)
        (cls.links / "realdir").mkdir()
        (cls.links / "realdir" / "inner").write_bytes(b"I" * 5000)
        os.symlink("real.txt", cls.links / "alink")
        os.symlink("realdir", cls.links / "zlinkdir")
        os.symlink("/abs/path/target", cls.links / "abslink")
        os.symlink("no/such/target", cls.links / "dangle")
        os.symlink("../links", cls.links / "uplink")
        cls.modes = tree("modes")
        for name, m in [("m600", 0o600), ("m640", 0o640), ("m755", 0o755),
                        ("m777", 0o777), ("m400", 0o400), ("suid", 0o4755),
                        ("sgid", 0o2755), ("sticky", 0o1755)]:
            p = cls.modes / name
            p.write_bytes(b"M")
            p.chmod(m)
        d1 = cls.modes / "d700"
        d1.mkdir()
        d1.chmod(0o700)
        (d1 / "inside").write_bytes(b"I")
        d2 = cls.modes / "d2755"
        d2.mkdir()
        d2.chmod(0o2755)
        (d2 / "inside").write_bytes(b"J")
        cls.uni = tree("uni")
        for name in ["héllo.txt", "é.txt", "Ångström",
                     "Ωmega", "中文文件", "가나다.txt",
                     "emoji😀.bin", "Ωohm", "ﬀlig", "ünïcödé Ñame"]:
            (cls.uni / name).write_bytes(b"U")
        cls.longn = tree("longn")
        (cls.longn / ("A" * 255)).write_bytes(b"L")
        (cls.longn / ("b" * 100 + ".txt")).write_bytes(b"M")
        (cls.longn / "a:b:c").write_bytes(b"C")
        (cls.longn / ".hidden").write_bytes(b"H")
        cls.collide = tree("collide")
        (cls.collide / "Foo.txt").write_bytes(b"1")
        (cls.collide / "foo.TXT").write_bytes(b"2")
        (cls.collide / "Bar").write_bytes(b"3")
        (cls.collide / "bar").write_bytes(b"4")
        cls.deep = tree("deep")
        cur = cls.deep
        for i in range(12):
            cur = cur / ("level%d" % i)
            cur.mkdir()
        (cur / "bottom.txt").write_bytes(b"deep\n")
        cls.fragsrc = tree("fragsrc")
        (cls.fragsrc / "big.bin").write_bytes(b"F" * 200000)
        (cls.fragsrc / "small.bin").write_bytes(b"S" * 100)
        cls.fifo = tree("fifotree")
        (cls.fifo / "regular").write_bytes(b"R")
        os.mkfifo(cls.fifo / "apipe")
        cls.counter = 0

    def _run_both(self, args, cwd=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_HFS] + args, capture_output=True,
                           text=True, cwd=cwd)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        return a

    def _run_both_traceback(self, args, proto_line, cwd=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_HFS] + args, capture_output=True,
                           text=True, cwd=cwd)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd)
        self.assertEqual(a.returncode, 1, (args, a.stderr[-300:]))
        self.assertTrue(a.stderr.startswith("Traceback"), (args, a.stderr))
        self.assertEqual((b.returncode, b.stdout), (1, ""), args)
        self.assertEqual(b.stderr, proto_line, args)

    def _build_both(self, srcdir, extra):
        self.counter += 1
        da = Path(self.tmp.name) / ("ba%d" % self.counter)
        db = Path(self.tmp.name) / ("bb%d" % self.counter)
        da.mkdir(exist_ok=True)
        db.mkdir(exist_ok=True)
        args = ["build", "-o", "out.img"] + extra
        if srcdir is not None:
            args += ["--root", str(srcdir)]
        a = subprocess.run([PY, PY_HFS] + args, capture_output=True,
                           text=True, cwd=str(da))
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=str(db))
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(a.returncode, 0, (args, a.stderr))
        self.assertEqual((da / "out.img").read_bytes(),
                         (db / "out.img").read_bytes(), args)
        return da / "out.img"

    def _verify_both(self, image, extra=None):
        extra = extra or []
        args = ["verify", str(image)] + extra
        a = subprocess.run([PY, PY_HFS] + args, capture_output=True, text=True)
        b = subprocess.run([self.bin] + args, capture_output=True, text=True)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(a.returncode, 0, (args, a.stderr))
        return a

    def _verify_reject(self, data, msg, extra=None):
        self.counter += 1
        p = Path(self.tmp.name) / ("rej%d.img" % self.counter)
        p.write_bytes(data)
        self._run_both_traceback(["verify", str(p)] + (extra or []),
                                 "hfs: %s\n" % msg)

    def test_usage_sweep(self):
        work = Path(self.tmp.name) / "usagecwd"
        work.mkdir(exist_ok=True)
        # keep the sweep side-effect free: point -o outputs at work dir names
        for args in USAGE_CASES:
            self._run_both(list(args), cwd=str(work))

    def test_builds_basic(self):
        self._build_both(self.empty, ["--free-mb", "0"])
        self._build_both(self.single, ["--free-mb", "0"])
        self._build_both(self.nested, ["--free-mb", "0"])
        self._build_both(self.nested, [])
        self._build_both(self.many, ["--free-mb", "0"])
        self._build_both(self.deep, ["--free-mb", "0"])
        self._build_both(None, ["--free-mb", "0"])
        self._build_both(None, [])

    def test_builds_links_modes(self):
        self._build_both(self.links, ["--free-mb", "0"])
        self._build_both(self.modes, ["--free-mb", "0"])
        self._build_both(self.fifo, ["--free-mb", "0"])

    def test_builds_unicode_long(self):
        self._build_both(self.uni, ["--free-mb", "0"])
        self._build_both(self.longn, ["--free-mb", "0"])

    def test_builds_colliding(self):
        self._build_both(self.collide, ["--free-mb", "0"])
        self._build_both(self.collide, ["--free-mb", "0", "--hfsplus"])

    def test_partition_size_free_variants(self):
        for part in ("mbr", "none"):
            self._build_both(self.nested, ["--free-mb", "0",
                                           "--partition", part])
        self._build_both(self.single, ["--partition", "none",
                                       "--size", "8388608"])
        self._build_both(self.single, ["--partition", "mbr",
                                       "--size", "9437184"])
        self._build_both(self.single, ["--partition", "none",
                                       "--size", "1000003"])
        self._build_both(self.nested, ["--free-mb", "1",
                                       "--partition", "none"])
        self._build_both(self.nested, ["--free-mb", "100",
                                       "--partition", "none"])
        self._build_both(self.nested, ["--free-mb", "-1",
                                       "--partition", "none"])
        self._build_both(self.nested, ["--free-mb", "-100",
                                       "--partition", "none"])

    def test_label_variants(self):
        self._build_both(self.single, ["--free-mb", "0", "--label", ""])
        self._build_both(self.single, ["--free-mb", "0",
                                       "--label", "my volume"])
        self._build_both(self.single, ["--free-mb", "0",
                                       "--label", "héllo Ω"])
        self._build_both(self.single, ["--free-mb", "0",
                                       "--label", "a:b/c"])
        self._build_both(self.single, ["--free-mb", "0",
                                       "--label", "x" * 255])
        self._run_both_traceback(
            ["build", "-o", os.path.join(self.tmp.name, "l.img"),
             "--root", str(self.single), "--label", "y" * 256],
            "hfs: HFS+ filename exceeds 255 UTF-16 units: %r\n" % ("y" * 256))

    def test_force_fragments(self):
        img = self._build_both(self.fragsrc,
                               ["--free-mb", "0", "--force-fragments", "10"])
        self._verify_both(img)
        self._build_both(self.fragsrc,
                         ["--free-mb", "0", "--force-fragments", "1"])
        self._build_both(self.fragsrc,
                         ["--free-mb", "0", "--force-fragments", "-3"])
        self._build_both(self.fragsrc,
                         ["--free-mb", "0", "--force-fragments", "0"])
        self._build_both(self.fragsrc,
                         ["--free-mb", "0", "--force-fragments", "999"])
        img2 = self._build_both(self.fragsrc,
                                ["--free-mb", "0", "--force-fragments", "10",
                                 "--partition", "none"])
        self._verify_both(img2)

    def test_hfsplus_mode(self):
        img = self._build_both(self.nested,
                               ["--free-mb", "0", "--hfsplus"])
        self._verify_both(img)
        self._build_both(self.uni, ["--free-mb", "0", "--hfsplus"])

    def test_verify_accept(self):
        for src, extra in [(self.empty, []), (self.single, []),
                           (self.nested, ["--partition", "none"]),
                           (self.links, []), (self.modes, []),
                           (self.uni, []), (self.many, [])]:
            img = self._build_both(src, ["--free-mb", "0"] + extra)
            self._verify_both(img)
        img = self._build_both(None, ["--free-mb", "0"])
        self._verify_both(img)
        self._verify_both(img, ["--slice", "0"])

    def test_verify_slice(self):
        img = self._build_both(self.nested, ["--free-mb", "0"])
        self._verify_both(img, ["--slice", "0"])
        self._verify_reject(img.read_bytes(),
                            "expected MBR partition type 0xAF, got 0x00",
                            ["--slice", "1"])
        self._verify_reject(img.read_bytes(),
                            "slice_index must be in 0..3",
                            ["--slice", "4"])
        self._verify_reject(img.read_bytes(),
                            "slice_index must be in 0..3",
                            ["--slice", "-1"])
        self._verify_reject(img.read_bytes(),
                            "slice_index must be in 0..3",
                            ["--slice", "999999999999999999999"])
        bare = self._build_both(self.nested,
                                ["--free-mb", "0", "--partition", "none"])
        self._verify_reject(bare.read_bytes(),
                            "slice_index given for a bare HFS+/HFSX volume",
                            ["--slice", "0"])

    def test_verify_reject(self):
        img = self._build_both(self.nested, ["--free-mb", "0",
                                             "--partition", "none"])
        data = bytearray(img.read_bytes())
        self._verify_reject(bytes(data[:1000]),
                            "image size is too small or not a multiple of 512B")
        odd = bytes(data) + b"X"
        self._verify_reject(odd,
                            "image size is too small or not a multiple of 512B")
        self._verify_reject(b"\x00" * 16384,
                            "neither bare HFS+/HFSX nor valid 0xAA55 MBR")
        alt = bytearray(data)
        alt[-1024 + 40] ^= 0xFF
        self._verify_reject(bytes(alt),
                            "primary and alternate HFSPlusVolumeHeader differ")
        mbr_img = self._build_both(self.nested, ["--free-mb", "0"])
        mdata = bytearray(mbr_img.read_bytes())
        voff = 2048 * 512 + 1024
        mdata[voff + 1] ^= 0xFF
        mdata[len(mdata) - 1024 + 1] ^= 0xFF
        self._verify_reject(bytes(mdata), "unknown HFS signature 0x48a7")
        bs = bytearray(data)
        bs[1024 + 42] = 0x0F  # blockSize 4096 -> 4095
        bs[1024 + 43] = 0xFF
        bs[len(bs) - 1024 + 42] = 0x0F
        bs[len(bs) - 1024 + 43] = 0xFF
        self._verify_reject(bytes(bs), "invalid blockSize 4095")

    def test_build_errors(self):
        out = os.path.join(self.tmp.name, "err.img")
        self._run_both_traceback(
            ["build", "-o", out, "--root", "/nonexistent-tree-xyz"],
            "hfs: staging root is not a directory: /nonexistent-tree-xyz\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.single / "hello.txt")],
            "hfs: staging root is not a directory: %s\n"
            % str(self.single / "hello.txt"))
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.nested),
             "--partition", "mbr", "--size", "100"],
            "hfs: image size too small for MBR + HFS+ volume\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.nested),
             "--partition", "mbr", "--size", "1114112"],
            "hfs: image size too small for MBR + HFS+ volume\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.empty),
             "--partition", "none", "--size", "0"],
            "hfs: staged content requires 172032 bytes, "
            "exceeding fixed size 0\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.empty),
             "--partition", "none", "--size", "-5"],
            "hfs: staged content requires 172032 bytes, "
            "exceeding fixed size 0\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.empty),
             "--partition", "none", "--size", "4096"],
            "hfs: staged content requires 176128 bytes, "
            "exceeding fixed size 4096\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.empty),
             "--free-mb", "999999999999999999999"],
            "hfs: cannot fit 'int' into an index-sized integer\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.single),
             "--partition", "mbr", "--size", "1114113"],
            "hfs: staged content requires 180224 bytes, "
            "exceeding fixed size 69632\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", str(self.empty),
             "--partition", "none", "--size", "65536"],
            "hfs: staged content requires 176128 bytes, "
            "exceeding fixed size 65536\n")
        self._run_both_traceback(
            ["build", "-o", out, "--root", "y"],
            "hfs: staging root is not a directory: y\n")
        self._run_both_traceback(
            ["verify", "-1"],
            "hfs: [Errno 2] No such file or directory: '-1'\n")
        self._run_both_traceback(
            ["verify", "/nonexistent-hfs-xyz.img"],
            "hfs: [Errno 2] No such file or directory: "
            "'/nonexistent-hfs-xyz.img'\n")

    def test_output_divergences(self):
        src = str(self.single)
        outdir = os.path.join(self.tmp.name, "isdir")
        Path(outdir).mkdir(exist_ok=True)
        self._run_both_traceback(
            ["build", "-o", outdir, "--root", src],
            "hfs: [Errno 21] Is a directory: %r\n" % outdir)
        self._run_both_traceback(
            ["build", "-o", "", "--root", src],
            "hfs: [Errno 21] Is a directory: '.'\n")
        # python creates missing output parent dirs; proto cannot (no mkdir).
        missing = os.path.join(self.tmp.name, "no-dir", "x.img")
        b = subprocess.run([self.bin, "build", "-o", missing,
                            "--root", src], capture_output=True, text=True)
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stderr,
                         "hfs: [Errno 2] No such file or directory: %r\n"
                         % missing)
        self.assertFalse(os.path.exists(missing))

    def test_permission_errors(self):
        root = Path(self.tmp.name) / "perm"
        root.mkdir()
        locked = root / "locked.txt"
        locked.write_bytes(b"secret")
        locked.chmod(0)
        sub = root / "noperm"
        sub.mkdir()
        (sub / "f.txt").write_bytes(b"f")
        sub.chmod(0)
        try:
            out = os.path.join(self.tmp.name, "perm.img")
            self._run_both_traceback(
                ["build", "-o", out, "--root", str(root)],
                "hfs: [Errno 13] Permission denied: %r\n" % str(locked))
        finally:
            locked.chmod(0o644)
            sub.chmod(0o755)

    def test_long_name_replaced(self):
        self._build_both(self.longn, ["--free-mb", "0"])


if __name__ == "__main__":
    unittest.main()
