#!/usr/bin/env python3
"""Host-only parity cases for tools/image/fat against fat.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P8):
- std.fs.stat reports special files as regular files, so they are read.
- std has no clock/rename: absent --timestamp uses the 1980 default epoch;
  output is written directly (no .tmp+replace, partial file stays on error).
- Python tracebacks (bad timestamp int, gmtime overflow, struct pack errors,
  output/manifest open errors) become one-line `fat: ...` rc 1.
- Magnitudes saturate (u64 parse, i32 geometry); full-Unicode upper is a
  subset (ASCII/Latin-1/Greek/basic Cyrillic/sharp-s).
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
PY_FAT = os.path.join(ROOT, "image", "fat.py")
PROTO_PKG = os.path.join(ROOT, "image", "fat")

USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hx"], ["-xh"], ["-h=x"],
    ["--help=foo"], ["--help="], ["--bogus"], ["--bogus", "-h"],
    ["--bogus", "xyz"], ["--bogus", "build"], ["-x"], ["--versio"],
    ["--bogus=1"], ["-="], ["--="], ["--=x"], ["--"], ["--", "build"],
    ["--", "wrap"], ["--", "-h"], ["--", "--help"], ["--", "--"], ["-h", "build"],
    ["buil"], ["wra"], ["buildx"], ["wrap2"], ["buld"], ["wrapp"],
    ["buildwrap"], ["wrapbuild"], ["bwrap"], ["bun"], ["xyz"],
    ["BUILD"], ["WRAP"], ["b"], ["w"], [""], ["-1"], ["-"],
    ["build"], ["build", "-h"], ["build", "--help"], ["build", "--h"],
    ["build", "src"], ["build", "-o", "out.img"], ["build", "src", "-o"],
    ["build", "--output"], ["build", "src", "--output="],
    ["build", "src", "-o="], ["build", "src", "-oout.img", "--timestamp", "0"],
    ["build", "src", "-o=out.img", "--timestamp", "0"],
    ["build", "src", "--output=out.img", "--timestamp", "0"],
    ["build", "src", "--out", "out.img", "--timestamp", "0"],
    ["build", "src", "-o", "out.img", "--timestamp"],
    ["build", "src", "-o", "out.img", "--timestamp", "--help"],
    ["build", "src", "-o", "out.img", "--timestamp", "-1"],
    ["build", "src", "-o", "out.img", "--timestamp=-1"],
    ["build", "src", "-o", "out.img", "--size-mb", "abc"],
    ["build", "src", "-o", "out.img", "--size-mb", "1.5"],
    ["build", "src", "-o", "out.img", "--offset-sectors", "abc"],
    ["build", "src", "-o", "out.img", "--offset", "2048"],
    ["build", "src", "-o", "out.img", "--o", "5"],
    ["build", "src", "-o", "out.img", "--no"],
    ["build", "src", "-o", "out.img", "--no-g"],
    ["build", "src", "-o", "out.img", "--no-gpt=x"],
    ["build", "src", "-o", "out.img", "--no-gpt="],
    ["build", "src", "-o", "out.img", "--label"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "3"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "03"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "+3"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", " 3"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "-1"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "64x"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "63"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster", "1_0"],
    ["build", "src", "-o", "out.img", "--sectors-per-cluster"],
    ["build", "src", "--bogus", "-o", "out.img"],
    ["build", "src", "extra", "-o", "out.img"],
    ["build", "-o", "out.img", "src", "extra1", "extra2"],
    ["--bogus", "build", "src", "-o", "out.img", "extra"],
    ["build", "src", "-o", "out.img", "--unknown", "--alsounknown"],
    ["--unknown", "build", "src", "-o", "out.img", "--timestamp", "0"],
    ["build", "src", "-o", "out.img", "-hx"],
    ["build", "src", "-o", "out.img", "-xh"],
    ["build", "-ho", "out.img", "src"],
    ["build", "-oh", "src"],
    ["build", "src", "-=x", "-o", "out.img"],
    ["build", "src", "--=", "-o", "out.img"],
    ["build", "src", "---", "-o", "out.img"],
    ["build", "src", "--help=x", "-o", "out.img"],
    ["build", "src", "-1", "-o", "out.img"],
    ["build", "-1", "-o", "out.img", "--timestamp", "0"],
    ["build", "-", "-o", "out.img", "--timestamp", "0"],
    ["build", "", "-o", "out.img", "--timestamp", "0"],
    ["build", "src", "-o", "", "--timestamp", "0"],
    ["build", "src", "extra", "-o", "out.img", "--bogus"],
    ["build", "srcdir", "--", "-o", "out.img", "--timestamp", "0"],
    ["build", "--", "srcdir", "-o", "out.img", "--timestamp", "0"],
    ["build", "src", "--", "-o", "out.img"],
    ["build", "-o", "out.img", "--timestamp", "0", "--", "srcdir"],
    ["build", "-o", "out.img", "--timestamp", "0", "srcdir", "--"],
    ["build", "-o", "out.img", "--timestamp", "0", "srcdir", "--", "extra"],
    ["build", "-o", "out.img", "--timestamp", "0", "--", "srcdir", "extra"],
    ["build", "-o", "out.img", "--timestamp", "0", "srcdir", "--", "--", "x"],
    ["build", "-o", "out.img", "--timestamp", "0", "srcdir", "--", "--"],
    ["build", "src", "-o", "out.img", "--timestamp", "0", "--", "--help"],
    ["build", "--", "--weird", "-o", "out.img"],
    ["build", "src", "-o", "out.img", "--timestamp", "0", "extra", "--"],
    ["build", "src", "-o", "a.img", "-o", "b.img", "--timestamp", "0"],
    ["build", "src", "-o", "out.img", "--fat", "x"],
    ["build", "src", "-o", "out.img", "--print-manifest"],
    ["build", "src", "-o", "out.img", "--print-manifest="],
    ["bogus", "-h"], ["bogus", "--bogus"],
    ["wrap"], ["wrap", "-h"], ["wrap", "--help"], ["wrap", "--h"],
    ["wrap", "--fat", "x"], ["wrap", "-o", "o"], ["wrap", "--fat"],
    ["wrap", "-o"], ["wrap", "extra"], ["wrap", "--", "--fat"],
    ["wrap", "--fat", "x", "-o", "o", "extra"],
    ["wrap", "--fat", "x", "-o", "o", "--timestamp", "0"],
    ["wrap", "--fat", "x", "-o", "o", "--no-gpt"],
    ["wrap", "--fat", "x", "-o", "o", "--sectors-per-cluster", "1"],
    ["wrap", "--fat", "x", "-o", "o", "--print-manifest", "m"],
    ["wrap", "--f", "x", "-o", "o"], ["wrap", "--fa", "x", "-o", "o"],
    ["wrap", "--offset", "2048"], ["wrap", "--fat", "x", "-o", "o", "--siz", "1"],
    ["wrap", "--fat", "x", "-o", "o", "--size-mb", "abc"],
    ["wrap", "--fat", "x", "-o", "o", "--offset-sectors", "abc"],
    ["wrap", "--fat", "x", "-o", "o", "--label"],
    ["wrap", "-hx"], ["wrap", "-xh"], ["wrap", "-h=x"], ["wrap", "--help=foo"],
    ["wrap", "--fat", "x", "-o", "o", "-hx"],
    ["wrap", "--fat", "x", "-o", "o", "-xh"],
    ["wrap", "-ho", "o", "--fat", "x"],
    ["wrap", "-oh", "--fat", "x"],
    ["wrap", "--fat", "x", "-o", "o", "-=x"],
    ["wrap", "--fat", "x", "-o", "o", "--="],
    ["wrap", "--fat", "x", "-o", "o", "---"],
    ["wrap", "--fat", "x", "-o", "o", "--", "extra"],
    ["wrap", "--fat", "x", "-o", "o", "--"],
    ["wrap", "--fat", "x", "-o", "o", "--", "--", "x"],
    ["wrap", "--fat", "x", "-o", "o", "extra", "--", "x2"],
    ["wrap", "--fat=x", "-o", "o"], ["wrap", "--fat=x", "-oo"],
    ["wrap", "--fat", "x", "-o"],
    ["--bogus", "wrap", "--fat", "x", "-o", "o"],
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


def _heading(text):
    """Python before 3.10 titled this help section "optional arguments:"."""
    return text.replace("optional arguments:", "options:")


class FatProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "fat-proto")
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
        (cls.nested / "exact.bin").write_bytes(b"E" * 512)
        (cls.nested / "exact2.bin").write_bytes(b"F" * 4096)
        (cls.nested / "short.c").write_bytes(b"int main(){}\n")
        cls.longnames = tree("longnames")
        (cls.longnames / ("A" * 40 + ".txt")).write_bytes(b"L")
        (cls.longnames / ("b" * 35)).write_bytes(b"M")
        (cls.longnames / "file.with.many.dots.txt").write_bytes(b"N")
        (cls.longnames / ".hidden").write_bytes(b"H")
        (cls.longnames / "sp ace!.dat").write_bytes(b"S")
        (cls.longnames / "trailing.").write_bytes(b"T")
        (cls.longnames / "noext").write_bytes(b"K")
        (cls.longnames / "exactly13ch.txt").write_bytes(b"Q")
        (cls.longnames / "UPPER.TXT").write_bytes(b"U")
        (cls.longnames / "lower.txt").write_bytes(b"l")
        cls.collide = tree("collide")
        for n in ("a-b.txt", "a_b.txt", "a b.txt", "a+b.txt", "aaaaaaa1.txt",
                  "aaaaaaa2.txt", "longname-1.dat", "longname 2.dat"):
            (cls.collide / n).write_bytes(b"C")
        (cls.collide / "sub").mkdir()
        (cls.collide / "sub" / "a-b").write_bytes(b"D")
        (cls.collide / "sub" / "a_b").write_bytes(b"E")
        cls.deep = tree("deep")
        cur = cls.deep
        for i in range(9):
            cur = cur / ("level%d" % i)
            cur.mkdir()
        (cur / "bottom.txt").write_bytes(b"deep\n")
        (cls.deep / "top.txt").write_bytes(b"top\n")
        cls.many = tree("many")
        for i in range(100):
            (cls.many / ("f%03d.dat" % i)).write_bytes(b"x" * (i % 7))
        cls.esz = tree("esz")
        (cls.esz / "xyz").write_bytes(b"noext short")
        cls.counter = 0
        cls.wrapfat = root / "wrapfat.img"
        subprocess.run([PY, PY_FAT, "build", str(cls.nested), "-o",
                        str(cls.wrapfat), "--timestamp", "315532800",
                        "--no-gpt", "--size-mb", "8"], check=True,
                       stdout=subprocess.DEVNULL)
        cls.smallfat = root / "smallfat.img"
        cls.smallfat.write_bytes(b"X" * 512)
        cls.midfat = root / "midfat.img"
        cls.midfat.write_bytes(bytes(range(256)) * 8)
        cls.emptyfat = root / "emptyfat.img"
        cls.emptyfat.write_bytes(b"")

    def _run_both(self, args, cwd=None, env=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_FAT] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        self.assertEqual((a.returncode, _heading(a.stdout), a.stderr),
                         (b.returncode, _heading(b.stdout), b.stderr), args)
        return a

    def _run_both_traceback(self, args, proto_line, cwd=None, env=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_FAT] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        self.assertEqual(a.returncode, 1, args)
        self.assertTrue(a.stderr.startswith("Traceback"), (args, a.stderr))
        self.assertEqual((b.returncode, b.stdout), (1, ""), args)
        self.assertEqual(b.stderr, proto_line, args)

    def _build_both(self, srcdir, extra, env=None):
        self.counter += 1
        da = Path(self.tmp.name) / ("ba%d" % self.counter)
        db = Path(self.tmp.name) / ("bb%d" % self.counter)
        da.mkdir(exist_ok=True)
        db.mkdir(exist_ok=True)
        args = ["build", str(srcdir), "-o", "out.img",
                "--print-manifest", "man.txt"] + extra
        a = subprocess.run([PY, PY_FAT] + args, capture_output=True,
                           text=True, cwd=str(da), env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=str(db), env=env)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(a.returncode, 0, (args, a.stderr))
        self.assertEqual((da / "out.img").read_bytes(),
                         (db / "out.img").read_bytes(), args)
        self.assertEqual((da / "man.txt").read_bytes(),
                         (db / "man.txt").read_bytes(), args)

    def _wrap_both(self, fat, extra, env=None):
        self.counter += 1
        da = Path(self.tmp.name) / ("wa%d" % self.counter)
        db = Path(self.tmp.name) / ("wb%d" % self.counter)
        da.mkdir(exist_ok=True)
        db.mkdir(exist_ok=True)
        args = ["wrap", "--fat", str(fat), "-o", "out.img"] + extra
        a = subprocess.run([PY, PY_FAT] + args, capture_output=True,
                           text=True, cwd=str(da), env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=str(db), env=env)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(a.returncode, 0, (args, a.stderr))
        self.assertEqual((da / "out.img").read_bytes(),
                         (db / "out.img").read_bytes(), args)

    def _env(self, sde):
        env = dict(os.environ)
        if sde is None:
            env.pop("SOURCE_DATE_EPOCH", None)
        else:
            env["SOURCE_DATE_EPOCH"] = sde
        return env

    def test_usage_sweep(self):
        work = Path(self.tmp.name) / "usagecwd"
        work.mkdir(exist_ok=True)
        for args in USAGE_CASES:
            self._run_both(list(args), cwd=str(work))

    def test_builds_byte_identical(self):
        for ts in ("0", "315532800", "1000000000", "-100", "253402300799",
                   "253402300800", "-62167219201", "123456789", "9999999999",
                   "4354819198"):
            self._build_both(self.nested, ["--timestamp", ts])
        self._build_both(self.empty, ["--timestamp", "315532800"])
        self._build_both(self.single, ["--timestamp", "315532800"])
        self._build_both(self.longnames, ["--timestamp", "0"])
        self._build_both(self.collide, ["--timestamp", "0"])
        self._build_both(self.deep, ["--timestamp", "42"])
        self._build_both(self.many, ["--timestamp", "42"])
        self._build_both(self.esz, ["--timestamp", "0"])
        self._build_both(self.single, ["--timestamp", " 1000 "])
        self._build_both(self.single, ["--timestamp", "1_000"])

    def test_size_spc_label_offset_variants(self):
        self._build_both(self.nested, ["--timestamp", "0", "--no-gpt",
                                       "--size-mb", "8"])
        self._build_both(self.nested, ["--timestamp", "0", "--no-gpt",
                                       "--size-mb", "16"])
        self._build_both(self.nested, ["--timestamp", "0", "--no-gpt",
                                       "--size-mb", "32"])
        for spc in ("1", "2", "4", "8"):
            self._build_both(self.nested, ["--timestamp", "0", "--no-gpt",
                                           "--size-mb", "16",
                                           "--sectors-per-cluster", spc])
        for spc in ("16", "32", "64"):
            self._run_both(["build", str(self.nested), "-o",
                            os.path.join(self.tmp.name, "spc.img"),
                            "--timestamp", "0", "--no-gpt", "--size-mb", "16",
                            "--sectors-per-cluster", spc])
        self._build_both(self.nested, ["--timestamp", "0",
                                       "--sectors-per-cluster", "32"])
        self._build_both(self.nested, ["--timestamp", "0",
                                       "--sectors-per-cluster", "64"])
        self._build_both(self.single, ["--timestamp", "0", "--label", "myvol"])
        self._build_both(self.single, ["--timestamp", "0", "--label",
                                       "averylonglabelthatexceeds"])
        self._build_both(self.single, ["--timestamp", "0", "--no-gpt",
                                       "--size-mb", "8", "--label", "héllo"])
        self._build_both(self.single, ["--timestamp", "0", "--label", "héllo",
                                      "--partition-name", "Pärtition Ñame"])
        self._build_both(self.single, ["--timestamp", "0",
                                       "--partition-name", "P" * 50])
        self._build_both(self.single, ["--timestamp", "0",
                                       "--partition-name", "é" * 40])
        self._build_both(self.single, ["--timestamp", "0", "--label", ""])
        for off in ("0", "1", "1024", "2048", "4096"):
            self._build_both(self.single, ["--timestamp", "0",
                                           "--offset-sectors", off])
        self._build_both(self.single, ["--timestamp", "0", "--no-gpt",
                                       "--offset-sectors", "999999"])
        self._build_both(self.empty, ["--timestamp", "0", "--no-gpt",
                                      "--size-mb", "8"])

    def test_wrap_variants(self):
        self._wrap_both(self.wrapfat, [])
        self._wrap_both(self.wrapfat, ["--size-mb", "32"])
        self._wrap_both(self.wrapfat, ["--offset-sectors", "1024"])
        self._wrap_both(self.wrapfat, ["--offset-sectors", "0"])
        self._wrap_both(self.wrapfat, ["--label", "héllo"])
        self._wrap_both(self.smallfat, [])
        self._wrap_both(self.smallfat, ["--offset-sectors", "0"])
        self._wrap_both(self.smallfat, ["--offset-sectors", "1"])
        self._wrap_both(self.midfat, ["--size-mb", "16"])
        self._wrap_both(self.emptyfat, [])
        odd = Path(self.tmp.name) / "odd.bin"
        odd.write_bytes(b"X" * 100)
        self._run_both(["wrap", "--fat", str(odd), "-o",
                        os.path.join(self.tmp.name, "w.img")])
        self._run_both(["wrap", "--fat", "/nonexistent-fat", "-o",
                        os.path.join(self.tmp.name, "w.img")])
        self._run_both(["wrap", "--fat", self.tmp.name, "-o",
                        os.path.join(self.tmp.name, "w.img")])
        self._run_both(["wrap", "--fat", str(self.smallfat), "-o",
                        os.path.join(self.tmp.name, "w.img"),
                        "--size-mb", "1"])
        self._run_both(["wrap", "--fat", str(self.smallfat), "-o",
                        os.path.join(self.tmp.name, "w.img"),
                        "--size-mb", "-1"])
        self._run_both(["wrap", "--fat", str(self.smallfat), "-o",
                        os.path.join(self.tmp.name, "w.img"),
                        "--size-mb", "0"])

    def test_build_errors(self):
        out = os.path.join(self.tmp.name, "err.img")
        self._run_both(["build", "/nonexistent-tree", "-o", out,
                        "--timestamp", "0"])
        self._run_both(["build", str(self.single / "hello.txt"), "-o", out,
                        "--timestamp", "0"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--size-mb", "1"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--size-mb", "0"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--size-mb", "-1"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--no-gpt", "--size-mb", "1"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--no-gpt", "--size-mb", "-1"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--no-gpt", "--size-mb", "8",
                        "--sectors-per-cluster", "64"])
        self._run_both(["build", str(self.nested), "-o", out,
                        "--timestamp", "0", "--size-mb", "2"])
        if os.path.exists(out):
            os.unlink(out)
        big = Path(self.tmp.name) / "bigfit"
        big.mkdir()
        (big / "big.bin").write_bytes(b"\x5a" * 9000000)
        self._run_both(["build", str(big), "-o", out, "--timestamp", "0",
                        "--no-gpt", "--size-mb", "8"])
        toomany = Path(self.tmp.name) / "toomany"
        toomany.mkdir()
        for i in range(600):
            (toomany / ("file%04d.txt" % i)).write_bytes(b"z")
        self._run_both(["build", str(toomany), "-o", out, "--timestamp", "0"])
        longf = Path(self.tmp.name) / "longf"
        longf.mkdir()
        (longf / ("A" * 255)).write_bytes(b"L")
        self._build_both(longf, ["--timestamp", "0"])
        uni = Path(self.tmp.name) / "uni"
        uni.mkdir()
        (uni / "héllo.txt").write_bytes(b"hi")
        self._run_both(["build", str(uni), "-o", out, "--timestamp", "0"])
        uni2 = Path(self.tmp.name) / "uni2"
        uni2.mkdir()
        (uni2 / "Ωmega.txt").write_bytes(b"hi")
        self._run_both(["build", str(uni2), "-o", out, "--timestamp", "0"])

    def test_timestamp_env(self):
        for sde in (None, "", "abc", "-5", "1234567890", "0"):
            self._build_both(self.single,
                             ["--timestamp", "SOURCE_DATE_EPOCH"],
                             env=self._env(sde))
            self._build_both(self.single,
                             ["--timestamp", "source_date_epoch"],
                             env=self._env(sde))
        self._build_both(self.single, ["--timestamp", "1234567890"],
                         env=self._env("1"))

    def test_timestamp_divergences(self):
        out = os.path.join(self.tmp.name, "ts.img")
        src = str(self.single)
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "abc"],
            "fat: invalid literal for int() with base 10: 'abc'\n")
        self._run_both_traceback(
            ["build", "/nonexistent-tree", "-o", out, "--timestamp", "abc"],
            "fat: invalid literal for int() with base 10: 'abc'\n")
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "99999999999999999999"],
            "fat: timestamp out of range for platform time_t\n")

    def test_negative_offset_divergence(self):
        out = os.path.join(self.tmp.name, "neg.img")
        self._run_both_traceback(
            ["build", str(self.single), "-o", out, "--timestamp", "0",
             "--offset-sectors", "-1"],
            "fat: 'Q' format requires 0 <= number <= 18446744073709551615\n")
        self._run_both_traceback(
            ["wrap", "--fat", str(self.smallfat), "-o", out,
             "--offset-sectors", "-1"],
            "fat: 'Q' format requires 0 <= number <= 18446744073709551615\n")
        self._run_both_traceback(
            ["build", str(self.single), "-o", out, "--timestamp", "0",
             "--size-mb", "16", "--offset-sectors", "-1"],
            "fat: 'Q' format requires 0 <= number <= 18446744073709551615\n")
        self._run_both_traceback(
            ["wrap", "--fat", str(self.emptyfat), "-o", out,
             "--offset-sectors", "0"],
            "fat: 'Q' format requires 0 <= number <= 18446744073709551615\n")

    def test_output_divergences(self):
        src = str(self.single)
        missing = os.path.join(self.tmp.name, "no-dir", "x.img")
        self._run_both_traceback(
            ["build", src, "-o", missing, "--timestamp", "0"],
            "fat: [Errno 2] No such file or directory: %r\n" % missing)
        self.assertFalse(os.path.exists(missing))
        self._run_both_traceback(
            ["build", src, "-o", self.tmp.name, "--timestamp", "0"],
            "fat: [Errno 21] Is a directory: %r\n" % self.tmp.name)
        man_bad = os.path.join(self.tmp.name, "no-dir", "m.txt")
        okout = os.path.join(self.tmp.name, "ok.img")
        args = ["build", src, "-o", okout, "--timestamp", "0",
                "--print-manifest", man_bad]
        a = subprocess.run([PY, PY_FAT] + args, capture_output=True, text=True)
        b = subprocess.run([self.bin] + args, capture_output=True, text=True)
        self.assertEqual(a.returncode, 1)
        self.assertTrue(a.stderr.startswith("Traceback"))
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stderr,
                         "fat: [Errno 2] No such file or directory: %r\n"
                         % man_bad)
        self.assertTrue(os.path.exists(okout))
        self._run_both_traceback(
            ["wrap", "--fat", str(self.smallfat), "-o", missing],
            "fat: [Errno 2] No such file or directory: %r\n" % missing)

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
            self._run_both(["build", str(root), "-o", out,
                            "--timestamp", "0"])
        finally:
            locked.chmod(0o644)
            sub.chmod(0o755)

    def test_symlink_refused(self):
        root = Path(self.tmp.name) / "links"
        root.mkdir()
        (root / "real.txt").write_bytes(b"R" * 100)
        (root / "realdir").mkdir()
        (root / "realdir" / "inner").write_bytes(b"I")
        os.symlink("real.txt", root / "alink")
        os.symlink("realdir", root / "zlinkdir")
        out = os.path.join(self.tmp.name, "links.img")
        a = subprocess.run([PY, PY_FAT, "build", str(root), "-o", out,
                            "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(a.returncode, 1)
        self.assertEqual(a.stderr,
                         "fat: refusing to stage symlink: %s%s\n"
                         % (root, os.sep + "alink"))
        b = subprocess.run([self.bin, "build", str(root), "-o", out,
                            "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual((b.returncode, b.stderr), (1, a.stderr))
        self.assertFalse(os.path.exists(out))
        dang = Path(self.tmp.name) / "dangle"
        dang.mkdir()
        os.symlink("nope", dang / "dangle")
        a2 = subprocess.run([PY, PY_FAT, "build", str(dang), "-o", out,
                             "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(a2.returncode, 1)
        self.assertIn("refusing to stage symlink", a2.stderr)
        b2 = subprocess.run([self.bin, "build", str(dang), "-o", out,
                             "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(b2.returncode, 1)
        self.assertEqual(b2.stderr, a2.stderr)

    def test_no_timestamp_default(self):
        da = Path(self.tmp.name) / "nots-a"
        db = Path(self.tmp.name) / "nots-b"
        da.mkdir(exist_ok=True)
        db.mkdir(exist_ok=True)
        a = subprocess.run([PY, PY_FAT, "build", str(self.single), "-o",
                            "out.img", "--timestamp", "315532800"],
                           capture_output=True, text=True, cwd=str(da))
        self.assertEqual(a.returncode, 0)
        b = subprocess.run([self.bin, "build", str(self.single), "-o",
                            "out.img"], capture_output=True, text=True,
                           cwd=str(db))
        self.assertEqual(b.returncode, 0, b.stderr)
        self.assertEqual((da / "out.img").read_bytes(),
                         (db / "out.img").read_bytes())
        b2 = subprocess.run([self.bin, "build", str(self.single), "-o",
                             "out.img", "--timestamp", ""],
                            capture_output=True, text=True, cwd=str(db))
        self.assertEqual(b2.returncode, 0, b2.stderr)
        self.assertEqual((da / "out.img").read_bytes(),
                         (db / "out.img").read_bytes())


if __name__ == "__main__":
    unittest.main()
