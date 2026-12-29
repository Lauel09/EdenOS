#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""tools/lib/denim.sh selects a compiler and refuses Denim older than 0.2.62."""
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LIB = ROOT / "tools" / "lib" / "denim.sh"
sys.path.insert(0, str(HERE / "lib"))
from eden_denim import denim_compiler  # noqa: E402


def fake_denim(directory, version):
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / "denim"
    path.write_text("#!/bin/sh\necho 'denim %s (fake)'\n" % version)
    path.chmod(0o755)
    return path


class DenimCompilerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = pathlib.Path(self.tmp.name)
        self.home = self.dir / "home"
        self.home.mkdir()

    def env_for(self, bindir, **extra):
        env = {"PATH": "%s:/usr/bin:/bin" % bindir, "HOME": str(self.home)}
        env.update(extra)
        return env

    def run_lib(self, bindir, **extra):
        return subprocess.run(["sh", str(LIB)], env=self.env_for(bindir, **extra),
                              capture_output=True, text=True)

    def test_rejects_old_with_clear_message(self):
        bindir = self.dir / "old"
        fake_denim(bindir, "0.2.4")
        result = self.run_lib(bindir)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Denim 0.2.4", result.stderr)
        self.assertIn("0.2.62 or newer is required", result.stderr)

    def test_accepts_minimum_and_newer(self):
        for version in ("0.2.62", "0.3.0", "1.0.0"):
            with self.subTest(version=version):
                bindir = self.dir / version
                fake_denim(bindir, version)
                result = self.run_lib(bindir)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(), str(bindir / "denim"))

    def test_rejects_0_2_61_and_explicit_old_override(self):
        bindir = self.dir / "new"
        new = fake_denim(bindir, "0.2.62")
        old = fake_denim(self.dir / "explicit", "0.2.4")
        self.assertEqual(self.run_lib(bindir).returncode, 0)
        before = self.dir / "before"
        fake_denim(before, "0.2.61")
        self.assertNotEqual(self.run_lib(before).returncode, 0)
        result = self.run_lib(bindir, DENIM=str(old))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Denim 0.2.4", result.stderr)
        result = self.run_lib(self.dir / "empty", DENIM=str(old))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(str(new), self.run_lib(bindir).stdout)

    def test_consumer_and_python_bridge_reject_old(self):
        old = fake_denim(self.dir / "old", "0.2.4")
        env = self.env_for(old.parent, DENIM=str(old))
        result = subprocess.run(
            ["sh", str(ROOT / "tools" / "clt" / "denim-xcrun.sh"), str(self.dir / "out")],
            env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("0.2.62 or newer is required", result.stderr)
        with mock.patch.dict(os.environ, env, clear=True):
            with self.assertRaises(RuntimeError) as caught:
                denim_compiler("DENIM")
        self.assertIn("0.2.62 or newer is required", str(caught.exception))


if __name__ == "__main__":
    unittest.main()
