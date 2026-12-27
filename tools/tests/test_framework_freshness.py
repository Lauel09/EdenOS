# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Host tests for tools/tests/desktop-e2e/framework_freshness.py."""
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent / "desktop-e2e" / "framework_freshness.py"


class FrameworkFreshness(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        top = Path(self.tmp.name)
        self.repo, self.sysroot = top / "repo", top / "sysroot"
        self.source = self.repo / "Frameworks/A/a.m"
        self.binary = self.sysroot / "System/Library/Frameworks/A.framework/A"
        self.source.parent.mkdir(parents=True)
        self.binary.parent.mkdir(parents=True)
        self.git("init", "-q")
        self.now = time.time()
        self.write(self.source, "1", -100)
        self.commit()
        self.write(self.binary, "built", -90)

    def git(self, *args):
        env = dict(os.environ, GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null")
        subprocess.run(["git", "-C", str(self.repo), "-c", "user.name=t", "-c", "user.email=t@example.invalid", *args],
                       check=True, capture_output=True, env=env)

    def commit(self):
        self.git("add", ".")
        self.git("commit", "-qm", "change")

    def write(self, path, text, age):
        path.write_text(text, encoding="utf-8")
        os.utime(path, (self.now + age, self.now + age))

    def check(self):
        return subprocess.run([sys.executable, "-I", str(TOOL), "--repo", str(self.repo), "--sysroot", str(self.sysroot)],
                              capture_output=True, text=True).returncode

    def test_edit_makes_it_outdated_until_rebuilt(self):
        self.assertEqual(self.check(), 0)
        self.write(self.source, "2", -80)
        self.assertEqual(self.check(), 1)
        self.write(self.binary, "rebuilt", -70)
        self.assertEqual(self.check(), 0)

    def test_commit_after_build_stays_current(self):
        self.write(self.source, "2", -95)
        self.assertEqual(self.check(), 0)
        self.commit()
        self.assertEqual(self.check(), 0)

    def test_merged_change_is_outdated(self):
        self.assertEqual(self.check(), 0)
        self.write(self.source, "3", -80)
        self.commit()
        self.assertEqual(self.check(), 1)

    def test_documents_do_not_count(self):
        self.assertEqual(self.check(), 0)
        self.write(self.source.parent / "notes.md", "text", 0)
        self.assertEqual(self.check(), 0)

    def test_old_build_without_record(self):
        self.write(self.binary, "built", -2 * 86400)
        self.assertEqual(self.check(), 1)

    def test_no_binaries_is_an_error(self):
        self.binary.unlink()
        self.assertEqual(self.check(), 2)


if __name__ == "__main__":
    unittest.main()
