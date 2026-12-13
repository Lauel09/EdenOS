#!/usr/bin/env python3
"""Host-only parity cases for tools/image/stamp against stamp.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P12):
- Python tracebacks (UnicodeEncodeError for invalid-UTF-8 --sysroot names
  and MISSING lines) become the one-line last-line message, rc 1 kept.
- An r-only (no-x) parent directory: python os.walk groups children by
  readdir d_type, stat-follow fails, so order can differ (rc 0 kept).
- /usr/bin/ruby is required for lstat metadata (no std lstat/mtime_ns).
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
REPO = os.path.dirname(TOOLS)
PY = sys.executable
PY_STAMP = os.path.join(TOOLS, "image", "stamp.py")
PROTO_PKG = os.path.join(TOOLS, "image", "stamp")
T0 = 1700000000000000000


def _proto_bin():
    exe = os.environ.get("PROTO")
    if exe:
        return exe
    found = shutil.which("proto")
    if found:
        return found
    cand = os.path.expanduser("~/.local/bin/proto")
    if os.path.exists(cand):
        return cand
    raise unittest.SkipTest("proto compiler not found (set PROTO)")


class StampProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls._cleanup)
        cls.bin = os.path.join(cls.tmp.name, "stamp-proto")
        subprocess.run([_proto_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.seq = 0
        cls.made = []
        cls.root = os.path.join(cls.tmp.name, "root")
        cls.build = os.path.join(cls.tmp.name, "build")
        cls._fixture()

    @classmethod
    def _cleanup(cls):
        subprocess.run(["chmod", "-R", "u+rwX", cls.tmp.name],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        cls.tmp.cleanup()

    @classmethod
    def _w(cls, base, rel, data=b"x", mode=0o644):
        cls.seq += 1
        p = os.path.join(base, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as fh:
            fh.write(data)
        os.chmod(p, mode)
        cls.made.append(p)
        return p

    @classmethod
    def _d(cls, base, rel, mode=0o755):
        p = os.path.join(base, rel)
        os.makedirs(p, exist_ok=True)
        os.chmod(p, mode)
        cls.made.append(p)
        return p

    @classmethod
    def _fixture(cls):
        # Source side (ROOT): BSD/etc files, tools, man pages, locale.
        for rel in ("BSD/etc/master.passwd", "BSD/etc/passwd", "BSD/etc/group",
                    "BSD/etc/hosts", "BSD/etc/shells", "BSD/etc/profile",
                    "BSD/etc/zprofile", "BSD/etc/zshrc",
                    "tools/xnu-boot.sh", "tools/image/hfs.py",
                    "tools/symaudit.py"):
            cls._w(cls.root, rel, b"src\n")
        cls._w(cls.root, "BSD/usr.bin/man/pages/ls.1", b".TH\n")
        cls._w(cls.root, "BSD/share/locale/en_US", b"loc\n")
        # Sysroot side (BUILD/sysroot).
        sr = os.path.join(cls.build, "sysroot")
        cls._w(sr, "bin/sh", b"#!/bin/sh\n", 0o755)
        cls._w(sr, "bin/zfile", b"z")
        cls._w(sr, "bin/Afile", b"A")
        cls._w(sr, "bin/sub/deep", b"d", 0o600)
        cls._d(sr, "bin/emptydir", 0o751)
        cls._w(sr, "bin/-dash", b"-")
        cls._w(sr, "bin/with\nnl", b"n")
        cls._w(sr, "bin/with|pipe", b"p")
        cls._w(sr, "bin/sp ace", b"s")
        cls._w(sr, "bin/éfile", b"u")
        cls._d(sr, "bin/Édir", 0o755)
        cls._w(sr, "bin/nopermfile", b"0", 0o000)
        os.symlink("sh", os.path.join(sr, "bin", "linkfile"))
        os.symlink("sub", os.path.join(sr, "bin", "linkdir"))
        os.symlink("nope", os.path.join(sr, "bin", "broken"))
        os.symlink("../bin", os.path.join(sr, "bin", "loop"))
        os.mkfifo(os.path.join(sr, "bin", "fifo"))
        cls.made += [os.path.join(sr, "bin", n) for n in
                     ("linkfile", "linkdir", "broken", "loop", "fifo")]
        cls._w(sr, "bin/setuid", b"s", 0o4755)
        cls._w(sr, "usr/bin/tool", b"t", 0o755)
        cls._w(sr, "usr/lib/libx.dylib", b"\xcf\xfa", 0o755)
        cls._w(sr, "private/etc/hosts", b"127.0.0.1\n")
        cls._w(sr, "System/Library/CoreServices/SystemVersion.plist",
               b"<plist/>\n")
        cls._w(sr, "System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer",
               b"ws", 0o755)
        cls._d(sr, "sbin", 0o777)
        p = cls._w(sr, "bin/old", b"o")
        os.utime(p, ns=(-100000000, -100000000))
        cls.made.remove(p)
        p = cls._w(sr, "bin/future", b"f")
        os.utime(p, ns=(4102444800999999999, 4102444800999999999))
        cls.made.remove(p)
        p = cls._w(sr, "bin/epochns", b"e")
        os.utime(p, ns=(1, 1))
        cls.made.remove(p)
        # Fixed mtimes for everything else, deepest first.
        for p in sorted(set(cls.made), key=lambda q: -q.count(os.sep)):
            try:
                os.utime(p, ns=(T0 + cls.seq, T0 + cls.seq),
                         follow_symlinks=False)
            except OSError:
                pass
            cls.seq += 17

    def _run_both(self, args, cwd=None):
        a = subprocess.run([PY, PY_STAMP] + args, capture_output=True,
                           cwd=cwd or self.tmp.name)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=cwd or self.tmp.name)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        return a

    def _run_both_bytes(self, args):
        a = subprocess.run([PY.encode(), PY_STAMP.encode()] + args,
                           capture_output=True, cwd=self.tmp.name.encode())
        b = subprocess.run([self.bin.encode()] + args, capture_output=True,
                           cwd=self.tmp.name.encode())
        return a, b

    def test_usage_and_unknown(self):
        for args in ([], [self.root], [self.root, self.build, "extra"],
                     [self.root, self.build, "--bogus"],
                     [self.root, self.build, "--sysroot"],
                     [self.root, self.build, "--job"],
                     [self.root, self.build, "--sysroot", "sysroot", "zz"],
                     [self.root, self.build, "-h"],
                     [self.root, self.build, "--"]):
            a = self._run_both(args)
            self.assertEqual(a.returncode, 2, args)

    def test_basic_and_sysroot_variants(self):
        self._run_both([self.root, self.build])
        self._run_both([self.root, self.build, "--sysroot", "sysroot"])
        self._run_both([self.root, self.build, "--sysroot", "sysroot-arm64"])
        self._run_both([self.root, self.build, "--sysroot", ""])
        self._run_both([self.root, self.build, "--sysroot", ".."])
        self._run_both([self.root, self.build, "--sysroot", "a//b"])
        self._run_both([self.root, self.build, "--sysroot", "../../x"])
        self._run_both([self.root, self.build,
                        "--sysroot", os.path.join(self.build, "sysroot")])
        self._run_both([self.root, self.build,
                        "--sysroot", "x", "--sysroot", "sysroot"])
        self._run_both([self.root + "/", self.build + "/"])
        self._run_both([self.root, self.build, "--sysroot", "--job"])

    def test_relative_paths(self):
        self._run_both(["root", "build"], cwd=self.tmp.name)
        self._run_both(["./root", "./build", "--sysroot", "sysroot"],
                       cwd=self.tmp.name)

    def test_missing_and_empty(self):
        gone = os.path.join(self.tmp.name, "gone")
        self._run_both([gone, gone])
        self._run_both([self.root, gone])
        empty_r = os.path.join(self.tmp.name, "emptyroot")
        empty_b = os.path.join(self.tmp.name, "emptybuild")
        os.makedirs(empty_r)
        os.makedirs(empty_b)
        self._run_both([empty_r, empty_b])
        os.makedirs(os.path.join(empty_b, "sysroot", "bin"))
        self._run_both([empty_r, empty_b])

    def test_jobs(self):
        job = os.path.join(self.tmp.name, "job.plist")
        with open(job, "wb") as fh:
            fh.write(b"<plist/>\n")
        os.chmod(job, 0o644)
        os.utime(job, ns=(T0, T0))
        self._run_both([self.root, self.build, "--job", job])
        self._run_both([self.root, self.build, "--job", job, "--job", job])
        self._run_both([self.root, self.build,
                        "--job", os.path.join(self.tmp.name, "nope.plist")])
        self._run_both([self.root, self.build, "--job",
                        os.path.join(self.build, "sysroot", "bin")])
        self._run_both([self.root, self.build, "--job", ""])
        self._run_both([self.root, self.build, "--job", "/"])
        self._run_both([self.root, self.build, "--job", "a/b/"])
        link = os.path.join(self.tmp.name, "joblink")
        os.symlink(job, link)
        self._run_both([self.root, self.build, "--job", link])
        self._run_both([self.root, self.build, "--job",
                        os.path.join(self.build, "sysroot", "bin") + "/"])
        self._run_both([self.root, self.build, "--sysroot", "sysroot",
                        "--job", job, "--job", ""])

    def test_unreadable(self):
        sr = os.path.join(self.build, "sysroot")
        inner = os.path.join(sr, "usr", "bin", "nopermdir")
        os.makedirs(inner)
        with open(os.path.join(inner, "secret"), "wb") as fh:
            fh.write(b"s")
        os.chmod(inner, 0o000)
        xonly = os.path.join(sr, "usr", "bin", "xonly")
        os.makedirs(os.path.join(xonly, "sub"))
        with open(os.path.join(xonly, "plain"), "wb") as fh:
            fh.write(b"p")
        os.chmod(xonly, 0o111)
        try:
            self._run_both([self.root, self.build])
        finally:
            os.chmod(inner, 0o755)
            os.chmod(xonly, 0o755)

    def test_ronly_grouping_divergence(self):
        # Python os.walk groups by readdir d_type; stat-follow fails under
        # an r-only parent, so order (hence the hash) can differ. rc/stderr
        # stay identical; documented in Docs/fleet/protolang-feedback.md P12.
        sr = os.path.join(self.build, "sysroot")
        ro = os.path.join(sr, "bin", "ronly")
        os.makedirs(os.path.join(ro, "aaa_dir"))
        with open(os.path.join(ro, "aaa_dir", "deep"), "wb") as fh:
            fh.write(b"d")
        with open(os.path.join(ro, "zzz_file"), "wb") as fh:
            fh.write(b"z")
        os.chmod(ro, 0o444)
        try:
            a = subprocess.run([PY, PY_STAMP, self.root, self.build],
                               capture_output=True, cwd=self.tmp.name)
            b = subprocess.run([self.bin, self.root, self.build],
                               capture_output=True, cwd=self.tmp.name)
            self.assertEqual(a.returncode, 0)
            self.assertEqual(b.returncode, 0)
            self.assertEqual(a.stderr, b"")
            self.assertEqual(b.stderr, b"")
            self.assertNotEqual(a.stdout, b.stdout)
        finally:
            os.chmod(ro, 0o755)

    def test_mutations_track(self):
        sr = os.path.join(self.build, "sysroot")
        victim = os.path.join(sr, "bin", "zfile")
        st = os.lstat(victim)
        before = subprocess.run([PY, PY_STAMP, self.root, self.build],
                                capture_output=True).stdout
        os.utime(victim, ns=(st.st_atime_ns, st.st_mtime_ns + 1000000000))
        a = self._run_both([self.root, self.build])
        self.assertNotEqual(a.stdout, before)
        os.chmod(victim, 0o640)
        a = self._run_both([self.root, self.build])
        os.symlink("Afile", os.path.join(sr, "bin", "newlink"))
        try:
            self._run_both([self.root, self.build])
        finally:
            os.unlink(os.path.join(sr, "bin", "newlink"))
            os.chmod(victim, 0o644)
            os.utime(victim, ns=(st.st_atime_ns, st.st_mtime_ns))

    def test_invalid_utf8_argv(self):
        a, b = self._run_both_bytes(
            [self.root.encode(), self.build.encode(), b"\xff"])
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        a, b = self._run_both_bytes(
            [self.root.encode(), self.build.encode(),
             b"--sysroot", b"\xc3\xa9sys"])
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))

    def test_invalid_sysroot_traceback_divergence(self):
        a, b = self._run_both_bytes(
            [self.root.encode(), self.build.encode(),
             b"--sysroot", b"\xff"])
        self.assertEqual(a.returncode, 1)
        self.assertIn(b"Traceback", a.stderr)
        last = a.stderr.strip().splitlines()[-1] + b"\n"
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stdout, b"")
        self.assertEqual(b.stderr, last)

    def test_invalid_job_missing_divergence(self):
        job = b"/tmp/bad" + bytes([0xFF]) + b".plist"
        a, b = self._run_both_bytes(
            [self.root.encode(), self.build.encode(), b"--job", job])
        self.assertEqual(a.returncode, 1)
        self.assertIn(b"Traceback", a.stderr)
        last = a.stderr.strip().splitlines()[-1] + b"\n"
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stdout, b"")
        self.assertEqual(b.stderr, last)

    def test_long_missing_job(self):
        job = "/" + "y" * 1100 + "/z.plist"
        self._run_both([self.root, self.build, "--job", job])
        job2 = os.path.join(self.build, "sysroot", "bin", "x" * 300)
        self._run_both([self.root, self.build, "--job", job2])

    def test_real_sysroot_arm64(self):
        build = os.path.join(REPO, "..", "build")
        sr = os.path.join(build, "sysroot-arm64")
        if not os.path.isdir(sr):
            self.skipTest("no sysroot-arm64 stage")
        a = subprocess.run([PY, PY_STAMP, REPO, build,
                            "--sysroot", "sysroot-arm64"],
                           capture_output=True)
        b = subprocess.run([self.bin, REPO, build,
                            "--sysroot", "sysroot-arm64"],
                           capture_output=True)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        self.assertEqual(a.returncode, 0)


if __name__ == "__main__":
    unittest.main()
