#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for dev workflow tool prove-pr.sh."""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DEV = REPO_ROOT / "tools" / "dev"
PROVE_PR = TOOLS_DEV / "prove-pr.sh"


def run_cmd(cmd, cwd=None, env=None):
    return subprocess.run(
        cmd,
        cwd=cwd or str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        errors="replace",
    )


def init_temp_repo(td: str) -> Path:
    """Create a minimal self-contained git repo with base + feature commit."""
    repo = Path(td) / "repo"
    repo.mkdir()
    run_cmd(["git", "init", "-b", "main"], cwd=str(repo))
    run_cmd(["git", "config", "user.name", "Test User"], cwd=str(repo))
    run_cmd(["git", "config", "user.email", "test@example.com"], cwd=str(repo))

    # Copy minimal tools needed by prove-pr.sh
    (repo / "tools" / "dev").mkdir(parents=True)
    (repo / "tools" / "fleet").mkdir(parents=True)
    (repo / "tools" / "tests").mkdir(parents=True)
    for rel in [
        "tools/dev/anti-cheat-lint.py",
        "tools/dev/prove-pr.sh",
        "tools/fleet/check-format.sh",
        "tools/tests/compare-parity.py",
    ]:
        src = REPO_ROOT / rel
        if src.is_file():
            shutil.copy2(src, repo / rel)
    cf_cfg = REPO_ROOT / ".clang-format"
    if cf_cfg.is_file():
        shutil.copy2(cf_cfg, repo / ".clang-format")

    (repo / "README.md").write_text(
        "\n".join(f"line {i}" for i in range(1, 31)) + "\n", encoding="utf-8"
    )
    (repo / "src").mkdir()
    (repo / "src" / "math_util.py").write_text(
        "def add(a, b):\n    return a - b\n", encoding="utf-8"
    )
    run_cmd(["git", "add", "."], cwd=str(repo))
    run_cmd(["git", "commit", "-m", "base commit"], cwd=str(repo))
    run_cmd(["git", "branch", "base-ref"], cwd=str(repo))
    return repo


class TestProvePr(unittest.TestCase):
    def test_rejects_vm_gate_without_boot_vm(self):
        res = run_cmd(["sh", str(PROVE_PR), "--vm-gate", "echo hi"])
        self.assertEqual(res.returncode, 2)
        self.assertIn("requires explicit --boot-vm", res.stderr)

    def test_rejects_empty_exempt_reason(self):
        res = run_cmd(["sh", str(PROVE_PR), "--exempt-base-fail", "   "])
        self.assertEqual(res.returncode, 2)
        self.assertIn("requires a non-empty reason", res.stderr)

    def test_fails_when_no_test_given_even_with_exempt_base_fail(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            out_dir = Path(td) / "out"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--exempt-base-fail", "docs only",
                "--out", str(out_dir),
            ], cwd=str(repo))
            self.assertEqual(res.returncode, 1, res.stdout + res.stderr)
            self.assertIn("--no-test", res.stdout + res.stderr)

    def test_passes_with_explicit_no_test_reason_recorded_in_summary(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            out_dir = Path(td) / "out"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--no-test", "documentation-only change",
                "--out", str(out_dir),
            ], cwd=str(repo))
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            summary = (out_dir / "SUMMARY.md").read_text(encoding="utf-8")
            self.assertIn("documentation-only change", summary)

    def test_base_log_rejects_zero_fail_count_and_unmatched_check_name(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            # Case A: "10 passed, FAIL: 0" must NOT be accepted as a base failure
            bad_log = Path(td) / "zero_fail.log"
            bad_log.write_text("10 passed, FAIL: 0\n", encoding="utf-8")
            res1 = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "echo CHECK alpha: PASS",
                "--base-log", str(bad_log),
                "--out", str(Path(td) / "out1"),
            ], cwd=str(repo))
            self.assertEqual(res1.returncode, 1, res1.stdout + res1.stderr)
            self.assertIn("FAIL [base-fail-proof]", res1.stdout)

            # Case B: CHECK beta: FAIL on base, but HEAD only runs CHECK alpha: PASS -> must FAIL
            mismatch_log = Path(td) / "mismatch.log"
            mismatch_log.write_text("CHECK beta: FAIL\n", encoding="utf-8")
            res2 = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "echo CHECK alpha: PASS",
                "--base-log", str(mismatch_log),
                "--out", str(Path(td) / "out2"),
            ], cwd=str(repo))
            self.assertEqual(res2.returncode, 1, res2.stdout + res2.stderr)
            self.assertIn("FAIL [base-fail-proof]", res2.stdout)

    def test_runs_same_test_in_base_worktree_with_new_tests_copied_in(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            # Fix src/math_util.py and add a new test under tools/tests/
            (repo / "src" / "math_util.py").write_text(
                "def add(a, b):\n    return a + b\n", encoding="utf-8"
            )
            (repo / "tools" / "tests" / "test_math_util.py").write_text(
                "import sys; sys.path.insert(0, 'src'); import math_util\n"
                "assert math_util.add(2, 3) == 5, 'wrong sum'\n"
                "print('CHECK math_add: PASS')\n",
                encoding="utf-8",
            )
            run_cmd(["git", "add", "src/math_util.py", "tools/tests/test_math_util.py"], cwd=str(repo))
            run_cmd(["git", "commit", "-m", "fix add with test"], cwd=str(repo))

            out_dir = Path(td) / "out"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "python3 tools/tests/test_math_util.py",
                "--out", str(out_dir),
            ], cwd=str(repo))
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertIn("PASS [base-fail-proof]", res.stdout)
            self.assertTrue((out_dir / "test-base.log").is_file())
            summary = (out_dir / "SUMMARY.md").read_text(encoding="utf-8")
            self.assertIn("exit=", summary)

            # A test that already passes on base must FAIL base-fail-proof
            out_dir2 = Path(td) / "out2"
            res2 = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "python3 -c 'print(\"always ok\")'",
                "--out", str(out_dir2),
            ], cwd=str(repo))
            self.assertEqual(res2.returncode, 1, res2.stdout + res2.stderr)
            self.assertIn("FAIL [base-fail-proof]", res2.stdout)

    def test_base_run_that_never_reached_the_test_is_no_proof(self):
        # The temporary base worktree has no ../build, and may lack a command.
        for cmd in ("test -f src/new.txt || { echo 'no build folder'; exit 1; }",
                    "sh tools/new-tool.sh"):
            with self.subTest(cmd=cmd), tempfile.TemporaryDirectory() as td:
                repo = init_temp_repo(td)
                (repo / "src" / "new.txt").write_text("x\n", encoding="utf-8")
                (repo / "tools" / "new-tool.sh").write_text("exit 0\n", encoding="utf-8")
                run_cmd(["git", "add", "."], cwd=str(repo))
                run_cmd(["git", "commit", "-m", "change"], cwd=str(repo))
                res = run_cmd([
                    "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                    "--base", "base-ref", "--skip-format", "--skip-verify-code",
                    "--test-cmd", cmd, "--out", str(Path(td) / "out"),
                ], cwd=str(repo))
                self.assertEqual(res.returncode, 1, res.stdout + res.stderr)
                self.assertIn("FAIL [base-fail-proof]", res.stdout)

    def test_check_format_runs_on_committed_changes_when_nothing_staged(self):
        cf = shutil.which("clang-format")
        if cf is None:
            for cand in [
                "/opt/homebrew/opt/llvm/bin/clang-format",
                "/usr/local/opt/llvm/bin/clang-format",
            ]:
                if os.path.isfile(cand) and os.access(cand, os.X_OK):
                    cf = cand
                    break
        if cf is None:
            self.skipTest("clang-format not available")
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            bad_c = repo / "tools" / "tests" / "unittests" / "bad_fmt.c"
            bad_c.parent.mkdir(parents=True, exist_ok=True)
            # Intentionally badly formatted Eden-owned C file, committed (nothing staged)
            bad_c.write_text("int   foo(  int a,int b ){return   a+b;}\n", encoding="utf-8")
            run_cmd(["git", "add", str(bad_c)], cwd=str(repo))
            run_cmd(["git", "commit", "-m", "add unformatted C file"], cwd=str(repo))

            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-verify-code",
                "--no-test", "format check test",
                "--out", str(Path(td) / "out"),
            ], cwd=str(repo))
            self.assertEqual(res.returncode, 1, res.stdout + res.stderr)
            self.assertIn("FAIL [check-format]", res.stdout)

    def test_passes_with_base_log_and_parity_table_and_no_vm(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            base_log = Path(td) / "base.log"
            macos_log = Path(td) / "macos.log"
            base_log.write_text("CHECK alpha: FAIL\nFAILS=1\n", encoding="utf-8")
            macos_log.write_text("CHECK alpha: PASS\n", encoding="utf-8")
            out_dir = Path(td) / "out"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "prove-pr.sh"),
                "--base", "base-ref",
                "--skip-format", "--skip-verify-code",
                "--target-cmd", "echo built targeted unit",
                "--test-cmd", "echo CHECK alpha: PASS",
                "--base-log", str(base_log),
                "--macos-log", str(macos_log),
                "--out", str(out_dir),
            ], cwd=str(repo))
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertIn("PASS [target-build-1]", res.stdout)
            self.assertIn("PASS [base-fail-proof]", res.stdout)
            self.assertIn("SKIP [vm-gate] no VM booted", res.stdout)
            parity_md = (out_dir / "parity-table.md").read_text(encoding="utf-8")
            self.assertIn("| alpha | PASS | FAIL | PASS | PASS |", parity_md)


if __name__ == "__main__":
    unittest.main(verbosity=2)
