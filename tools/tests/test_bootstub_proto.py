"""Host-only parity cases for tools/image/bootstub against bootstub.py."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PY = sys.executable
PY_BOOTSTUB = os.path.join(ROOT, "image", "bootstub.py")
PROTO_PKG = os.path.join(ROOT, "image", "bootstub")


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


class BootstubProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "bootstub-proto")
        subprocess.run([_proto_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.counter = 0

    def _out(self):
        self.counter += 1
        return os.path.join(self.tmp.name, "stub%d.bin" % self.counter)

    def _run(self, cmd, args):
        p = subprocess.run([cmd] + args, capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def _parity(self, args, out=None, expect_file=True):
        out_py = out_proto = None
        rc, so, se = self._run(PY, [PY_BOOTSTUB] + args)
        if out is not None and rc == 0 and os.path.exists(out):
            with open(out, "rb") as f:
                out_py = f.read()
            os.unlink(out)
        rc2, so2, se2 = self._run(self.bin, args)
        if out is not None and rc2 == 0 and os.path.exists(out):
            with open(out, "rb") as f:
                out_proto = f.read()
            os.unlink(out)
        self.assertEqual(rc, rc2)
        self.assertEqual(so, so2)
        self.assertEqual(se, se2)
        if out is not None:
            if rc == 0 and expect_file:
                self.assertIsNotNone(out_py)
                self.assertEqual(out_py, out_proto)
            elif rc == 0:
                self.assertFalse(os.path.exists(out))
            else:
                self.assertFalse(os.path.exists(out))
        return rc, so, se

    def test_default(self):
        out = self._out()
        rc, so, _ = self._parity(["-o", out], out=out)
        self.assertEqual(rc, 0)
        self.assertIn("(2048 bytes, 1 marker(s))", so)

    def test_markers(self):
        out = self._out()
        args = ["-o", out, "--marker", "AAA", "--marker", "",
                "--marker", "hello world", "--marker", "a\tb"]
        rc, so, _ = self._parity(args, out=out)
        self.assertEqual(rc, 0)
        self.assertIn("4 marker(s)", so)

    def test_delay_loops(self):
        for value in ("0", "1", "65535", "70000", "-3"):
            out = self._out()
            rc, _, _ = self._parity(
                ["-o", out, "--delay-loops", value], out=out)
            self.assertEqual(rc, 0)

    def test_load_sizes(self):
        for size in ("1024", "4096", "2048"):
            out = self._out()
            rc, so, _ = self._parity(
                ["-o", out, "--load-size", size], out=out)
            self.assertEqual(rc, 0)
            self.assertIn("(%s bytes," % size, so)

    def test_print_hex_writes_no_file(self):
        out = self._out()
        rc, so, _ = self._parity(["-o", out, "--print-hex"], out=out, expect_file=False)
        self.assertEqual(rc, 0)
        self.assertEqual(len(so.strip()), 4096)
        self.assertFalse(os.path.exists(out))

    def test_equals_abbrev_attached_forms(self):
        out = self._out()
        rc, _, _ = self._parity(
            ["-o" + out, "--mark=EQ", "--load=1024"], out=out)
        self.assertEqual(rc, 0)
        out = self._out()
        rc, _, _ = self._parity(
            ["--output=" + out, "--marker", "X"], out=out)
        self.assertEqual(rc, 0)

    def test_help(self):
        for flag in ("-h", "--help"):
            rc, so, se = self._parity([flag])
            self.assertEqual(rc, 0)
            self.assertEqual(se, "")
            self.assertTrue(so.startswith("usage: bootstub.py"))

    def test_usage_errors(self):
        cases = [
            ["--marker", "X"],
            ["-o", self._out(), "--load-size", "1000"],
            ["-o", self._out(), "--load-size", "0"],
            ["-o", self._out(), "--load-size", "-512"],
            ["-o", self._out(), "--load-size", "abc"],
            ["-o", self._out(), "--delay-loops", "1.5"],
            ["-o", self._out(), "--load-size"],
            ["-o", self._out(), "--marker"],
            ["-o"],
            ["-o", self._out(), "--bogus"],
        ]
        for args in cases:
            rc, _, _ = self._parity(args)
            self.assertEqual(rc, 2)

    def test_build_errors(self):
        out = self._out()
        rc, _, _ = self._parity(
            ["-o", out, "--load-size", "512",
             "--marker", "X" * 600], out=out)
        self.assertEqual(rc, 1)
        out = self._out()
        rc, _, _ = self._parity(
            ["-o", out, "--marker", "café"], out=out)
        self.assertEqual(rc, 1)
        out = self._out()
        rc, _, _ = self._parity(
            ["-o", out, "--marker", "x\U0001f600"], out=out)
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
