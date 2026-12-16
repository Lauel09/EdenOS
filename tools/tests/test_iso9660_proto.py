#!/usr/bin/env python3
"""Host-only parity cases for tools/image/iso9660 against iso9660.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P7):
- std.fs has no lstat: symlinks are followed (stat semantics) instead of
  refused; dangling links read as Errno 2; special files are read as files.
- std has no clock/rename: absent --timestamp uses the 1980 default epoch;
  output is written directly (no .tmp+replace, partial file stays on error).
- Python tracebacks (bad timestamp int, huge epoch, load sizes >65535,
  output/manifest open errors) become one-line `iso9660: ...` rc 1.
- Epoch magnitudes saturate at u64; years outside -999..9999 are rejected.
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
PY_ISO = os.path.join(ROOT, "image", "iso9660.py")
PROTO_PKG = os.path.join(ROOT, "image", "iso9660")

USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hx"], ["-xh"], ["-h=x"],
    ["--help=foo"], ["--help="], ["--bogus"], ["--bogus", "build"], ["-x"],
    ["--versio"], ["--bogus=1"], ["-="], ["--="], ["--=x"], ["--"], ["--", "build"],
    ["--", "-h"], ["--", "--help"], ["-h", "build"], ["buil"], ["buildx"],
    ["BUILD"], ["b"], [""], ["-1"], ["-"],
    ["build"], ["build", "-h"], ["build", "--help"], ["build", "--h"],
    ["build", "src"], ["build", "-o", "out.iso"], ["build", "src", "-o"],
    ["build", "--output"], ["build", "src", "--output="],
    ["build", "src", "-o="], ["build", "src", "-oout.iso", "--timestamp", "0"],
    ["build", "src", "-o=out.iso", "--timestamp", "0"],
    ["build", "src", "--output=out.iso", "--timestamp", "0"],
    ["build", "src", "--out", "out.iso", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--timestamp"],
    ["build", "src", "-o", "out.iso", "--timestamp", "--help"],
    ["build", "src", "-o", "out.iso", "--timestamp", "-1"],
    ["build", "src", "-o", "out.iso", "--timestamp=-1"],
    ["build", "src", "-o", "out.iso", "--lev", "1", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--l", "2", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--level", "0"],
    ["build", "src", "-o", "out.iso", "--level", "3"],
    ["build", "src", "-o", "out.iso", "--level", "03"],
    ["build", "src", "-o", "out.iso", "--level", "+3"],
    ["build", "src", "-o", "out.iso", "--level", " 3"],
    ["build", "src", "-o", "out.iso", "--level", "1_0"],
    ["build", "src", "-o", "out.iso", "--level", "-1"],
    ["build", "src", "-o", "out.iso", "--level", "abc"],
    ["build", "src", "-o", "out.iso", "--level", "1.0"],
    ["build", "src", "-o", "out.iso", "--level", "999999999999999999"],
    ["build", "src", "-o", "out.iso", "--level", "1", "--level", "2", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "0", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "-5", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size=-5", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "abc"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "1_0", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "0",
     "--boot-load-size", "4", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-load-size", "4",
     "--boot-load-size", "0", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--boot-", "1"],
    ["build", "src", "-o", "out.iso", "--boot-l", "1", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--e", "1"],
    ["build", "src", "-o", "out.iso", "--efi-l", "auto", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--t", "0"],
    ["build", "src", "-o", "out.iso", "--p", "m.txt", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--v", "VOL", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--volume-id"],
    ["build", "src", "--bogus", "-o", "out.iso"],
    ["build", "src", "extra", "-o", "out.iso"],
    ["build", "-o", "out.iso", "src", "extra1", "extra2"],
    ["--bogus", "build", "src", "-o", "out.iso", "extra"],
    ["build", "src", "-o", "out.iso", "--unknown", "--alsounknown"],
    ["--unknown", "build", "src", "-o", "out.iso", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "-hx"],
    ["build", "src", "-o", "out.iso", "-xh"],
    ["build", "-ho", "out.iso", "src"],
    ["build", "-oh", "src"],
    ["build", "src", "-=x", "-o", "out.iso"],
    ["build", "src", "--=", "-o", "out.iso"],
    ["build", "src", "---", "-o", "out.iso"],
    ["build", "src", "--help=x", "-o", "out.iso"],
    ["build", "src", "-1", "-o", "out.iso"],
    ["build", "-1", "-o", "out.iso", "--timestamp", "0"],
    ["build", "-", "-o", "out.iso", "--timestamp", "0"],
    ["build", "", "-o", "out.iso", "--timestamp", "0"],
    ["build", "src", "-o", "", "--timestamp", "0"],
    ["build", "src", "extra", "-o", "out.iso", "--bogus"],
    ["build", "srcdir", "--", "-o", "out.iso", "--timestamp", "0"],
    ["build", "--", "srcdir", "-o", "out.iso", "--timestamp", "0"],
    ["build", "-o", "out.iso", "--timestamp", "0", "--", "srcdir"],
    ["build", "-o", "out.iso", "--timestamp", "0", "srcdir", "--"],
    ["build", "-o", "out.iso", "--timestamp", "0", "srcdir", "--", "extra"],
    ["build", "-o", "out.iso", "--timestamp", "0", "--", "srcdir", "extra"],
    ["build", "-o", "out.iso", "--timestamp", "0", "srcdir", "--", "--", "extra2"],
    ["build", "src", "-o", "out.iso", "--timestamp", "0", "--", "--help"],
    ["build", "--", "--weird", "-o", "out.iso"],
    ["build", "src", "-o", "out.iso", "--timestamp", "0", "extra", "--"],
    ["build", "src", "-o", "a.iso", "-o", "b.iso", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--efi-image=-x", "--timestamp", "0"],
    ["build", "src", "-o", "out.iso", "--print-manifest"],
    ["build", "src", "-o", "out.iso", "--print-manifest="],
    ["bogus", "-h"], ["bogus", "--bogus"],
]


def _denim_bin():
    exe = os.environ.get("DENIM")
    if exe:
        return exe
    found = shutil.which("denim")
    if found:
        return found
    cand = os.path.expanduser("~/.local/bin/denim")
    if os.path.exists(cand):
        return cand
    raise unittest.SkipTest("denim compiler not found (set DENIM)")


class IsoProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "iso9660-denim")
        subprocess.run([_denim_bin(), "build", PROTO_PKG, "-o", cls.bin],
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
        (cls.nested / "exact.bin").write_bytes(b"E" * 2048)
        (cls.nested / "exact2.bin").write_bytes(b"F" * 4096)
        cls.longnames = tree("longnames")
        (cls.longnames / ("A" * 40 + ".txt")).write_bytes(b"L")
        (cls.longnames / ("b" * 35)).write_bytes(b"M")
        (cls.longnames / "file.with.many.dots.txt").write_bytes(b"N")
        (cls.longnames / ".hidden").write_bytes(b"H")
        (cls.longnames / "sp ace!.dat").write_bytes(b"S")
        (cls.longnames / "trailing.").write_bytes(b"T")
        (cls.longnames / "noext").write_bytes(b"K")
        cls.collide = tree("collide")
        for n in ("a-b.txt", "a_b.txt", "a b.txt", "a+b.txt"):
            (cls.collide / n).write_bytes(b"C")
        cls.boot = tree("boot")
        (cls.boot / "boot.img").write_bytes(b"\x00" * 1500)
        (cls.boot / "efi.bin").write_bytes(b"E" * 3500)
        (cls.boot / "sub").mkdir()
        (cls.boot / "sub" / "boot2").write_bytes(b"Z" * 10)
        deep = tree("deep")
        cur = deep
        for i in range(9):
            cur = cur / ("level%d" % i)
            cur.mkdir()
        (cur / "bottom.txt").write_bytes(b"deep\n")
        (deep / "top.txt").write_bytes(b"top\n")
        cls.deep = deep
        cls.many = tree("many")
        for i in range(100):
            (cls.many / ("f%03d.dat" % i)).write_bytes(b"x" * (i % 7))
        cls.big = tree("big")
        (cls.big / "big.bin").write_bytes(b"\x5a" * 2500000)
        cls.counter = 0

    def _run_both(self, args, cwd=None, env=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_ISO] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=cwd, env=env)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        return a

    def _run_both_traceback(self, args, proto_line, cwd=None, env=None):
        cwd = cwd or self.tmp.name
        a = subprocess.run([PY, PY_ISO] + args, capture_output=True,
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
        args = ["build", str(srcdir), "-o", "out.iso",
                "--print-manifest", "man.txt"] + extra
        a = subprocess.run([PY, PY_ISO] + args, capture_output=True,
                           text=True, cwd=str(da), env=env)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           text=True, cwd=str(db), env=env)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(a.returncode, 0, (args, a.stderr))
        self.assertEqual((da / "out.iso").read_bytes(),
                         (db / "out.iso").read_bytes(), args)
        self.assertEqual((da / "man.txt").read_bytes(),
                         (db / "man.txt").read_bytes(), args)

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
                   "-62167219201", "123456789"):
            self._build_both(self.nested, ["--timestamp", ts])
        self._build_both(self.empty, ["--timestamp", "315532800"])
        self._build_both(self.single, ["--timestamp", "315532800"])
        self._build_both(self.longnames, ["--timestamp", "0"])
        self._build_both(self.longnames, ["--timestamp", "0", "--level", "1"])
        self._build_both(self.collide, ["--timestamp", "0"])
        self._build_both(self.collide, ["--timestamp", "0", "--level", "1"])
        self._build_both(self.deep, ["--timestamp", "42"])
        self._build_both(self.many, ["--timestamp", "42"])
        self._build_both(self.big, ["--timestamp", "42"])
        self._build_both(self.single,
                         ["--timestamp", "0", "--volume-id", "CUSTOM VOL 1"])
        self._build_both(
            self.single,
            ["--timestamp", "0", "--volume-id",
             "a very long volume identifier over thirty two chars"])
        self._build_both(self.single,
                         ["--timestamp", "0", "--volume-id", "héllo wörld"])
        self._build_both(self.single, ["--timestamp", " 1000 "])
        self._build_both(self.single, ["--timestamp", "1_000"])

    def test_boot_variants(self):
        self._build_both(self.boot, ["--timestamp", "1000000000",
                                     "--boot-image", "boot.img",
                                     "--efi-image", "efi.bin"])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--boot-image", "sub/boot2",
                                     "--boot-load-size", "2",
                                     "--efi-image", "efi.bin",
                                     "--efi-load-size", "7"])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--efi-image", "EFI.BIN",
                                     "--efi-load-size", "AUTO"])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--efi-image", "efi.bin",
                                     "--efi-load-size", " 7 "])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--efi-image", "efi.bin",
                                     "--efi-load-size", "7_0"])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--efi-load-size", "abc"])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--boot-image", "", "--efi-image", ""])
        self._build_both(self.boot, ["--timestamp", "0",
                                     "--boot-image", "/boot.img/",
                                     "--boot-load-size", "65535"])

    def test_build_errors(self):
        out = os.path.join(self.tmp.name, "err.iso")
        base = ["build", str(self.single), "-o", out, "--timestamp", "0"]
        self._run_both(["build", "/nonexistent-tree", "-o", out,
                        "--timestamp", "0"])
        self._run_both(["build", str(self.single / "hello.txt"), "-o", out,
                        "--timestamp", "0"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--boot-image", "missing.bin"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--boot-image", "sub"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "boot.img/data"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "/"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "efi.bin", "--efi-load-size", "1"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "efi.bin", "--efi-load-size", "abc"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "efi.bin", "--efi-load-size", "-3"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--efi-image", "efi.bin", "--efi-load-size", "0"])
        self._run_both(["build", str(self.boot), "-o", out, "--timestamp", "0",
                        "--boot-image", "sub/boot2/extra"])
        self._run_both(base + ["--timestamp", "SOURCE_DATE_EPOCH"],
                       env=self._env("notanumber"))
        self.assertFalse(os.path.exists(out + ".tmp"))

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
        out = os.path.join(self.tmp.name, "ts.iso")
        src = str(self.single)
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "abc"],
            "iso9660: invalid literal for int() with base 10: 'abc'\n")
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "99999999999999999999"],
            "iso9660: timestamp out of range for platform time_t\n")
        b = subprocess.run([self.bin, "build", src, "-o", out,
                            "--timestamp", "253402300800"],
                           capture_output=True, text=True)
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stderr,
                         "iso9660: timestamp out of range for platform time_t\n")
        a = subprocess.run([PY, PY_ISO, "build", src, "-o", out,
                            "--timestamp", "253402300800"],
                           capture_output=True, text=True)
        self.assertEqual(a.returncode, 0)
    def test_load_size_traceback_divergence(self):
        out = os.path.join(self.tmp.name, "ls.iso")
        src = str(self.boot)
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "0",
             "--boot-image", "boot.img", "--boot-load-size", "70000"],
            "iso9660: 'H' format requires 0 <= number <= 65535\n")
        self._run_both_traceback(
            ["build", src, "-o", out, "--timestamp", "0",
             "--efi-image", "efi.bin", "--efi-load-size",
             "999999999999999999999"],
            "iso9660: 'H' format requires 0 <= number <= 65535\n")

    def test_output_divergences(self):
        src = str(self.single)
        missing = os.path.join(self.tmp.name, "no-dir", "x.iso")
        self._run_both_traceback(
            ["build", src, "-o", missing, "--timestamp", "0"],
            "iso9660: [Errno 2] No such file or directory: %r\n" % missing)
        self.assertFalse(os.path.exists(missing))
        self._run_both_traceback(
            ["build", src, "-o", self.tmp.name, "--timestamp", "0"],
            "iso9660: [Errno 21] Is a directory: %r\n" % self.tmp.name)
        man_bad = os.path.join(self.tmp.name, "no-dir", "m.txt")
        args = ["build", src, "-o", os.path.join(self.tmp.name, "ok.iso"),
                "--timestamp", "0", "--print-manifest", man_bad]
        a = subprocess.run([PY, PY_ISO] + args, capture_output=True, text=True)
        b = subprocess.run([self.bin] + args, capture_output=True, text=True)
        self.assertEqual(a.returncode, 1)
        self.assertTrue(a.stderr.startswith("Traceback"))
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stderr,
                         "iso9660: [Errno 2] No such file or directory: %r\n"
                         % man_bad)
        self.assertTrue(os.path.exists(args[3]))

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
            out = os.path.join(self.tmp.name, "perm.iso")
            self._run_both(["build", str(root), "-o", out,
                            "--timestamp", "0"])
        finally:
            locked.chmod(0o644)
            sub.chmod(0o755)

    def test_symlink_divergence(self):
        root = Path(self.tmp.name) / "links"
        root.mkdir()
        (root / "real.txt").write_bytes(b"R" * 100)
        (root / "realdir").mkdir()
        (root / "realdir" / "inner").write_bytes(b"I")
        os.symlink("real.txt", root / "alink")
        os.symlink("realdir", root / "zlinkdir")
        out = os.path.join(self.tmp.name, "links.iso")
        a = subprocess.run([PY, PY_ISO, "build", str(root), "-o", out,
                            "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(a.returncode, 1)
        self.assertEqual(a.stderr,
                         "iso9660: refusing to stage symlink: %s%s\n"
                         % (root, os.sep + "alink"))
        b = subprocess.run([self.bin, "build", str(root), "-o", out,
                            "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(b.returncode, 0, b.stderr)
        self.assertTrue(os.path.exists(out))
        dang = Path(self.tmp.name) / "dangle"
        dang.mkdir()
        os.symlink("nope", dang / "dangle")
        a2 = subprocess.run([PY, PY_ISO, "build", str(dang), "-o", out,
                             "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(a2.returncode, 1)
        self.assertIn("refusing to stage symlink", a2.stderr)
        b2 = subprocess.run([self.bin, "build", str(dang), "-o", out,
                             "--timestamp", "0"], capture_output=True, text=True)
        self.assertEqual(b2.returncode, 1)
        self.assertEqual(b2.stderr,
                         "iso9660: [Errno 2] No such file or directory: %r\n"
                         % str(dang / "dangle"))

    def test_no_timestamp_default(self):
        self._build_both(self.single, ["--timestamp", "315532800"])
        da = Path(self.tmp.name) / "nots-a"
        db = Path(self.tmp.name) / "nots-b"
        da.mkdir(exist_ok=True)
        db.mkdir(exist_ok=True)
        b = subprocess.run([self.bin, "build", str(self.single), "-o",
                            "out.iso"], capture_output=True, text=True,
                           cwd=str(db))
        self.assertEqual(b.returncode, 0, b.stderr)
        a = subprocess.run([PY, PY_ISO, "build", str(self.single), "-o",
                            "out.iso", "--timestamp", "315532800"],
                           capture_output=True, text=True, cwd=str(da))
        self.assertEqual(a.returncode, 0)
        self.assertEqual((da / "out.iso").read_bytes(),
                         (db / "out.iso").read_bytes())
        b2 = subprocess.run([self.bin, "build", str(self.single), "-o",
                             "out.iso", "--timestamp", ""], capture_output=True,
                            text=True, cwd=str(db))
        self.assertEqual(b2.returncode, 0, b2.stderr)
        self.assertEqual((da / "out.iso").read_bytes(),
                         (db / "out.iso").read_bytes())


if __name__ == "__main__":
    unittest.main()
