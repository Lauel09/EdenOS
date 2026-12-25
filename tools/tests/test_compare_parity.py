#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for tools/tests/compare-parity.py and tools/tests/macos-ref-run.py (stdlib only)."""

import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parent
SCRIPT_PATH = Path(os.environ.get("COMPARE_PARITY_SCRIPT", str(TESTS_DIR / "compare-parity.py")))
RUNNER_PATH = Path(os.environ.get("MACOS_REF_RUNNER_SCRIPT", str(TESTS_DIR / "macos-ref-run.py")))


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


compare_parity = load_module("compare_parity", SCRIPT_PATH)
macos_ref_run = load_module("macos_ref_run", RUNNER_PATH)


class CompareParityTests(unittest.TestCase):
    def test_exact_match_and_before_fix_progression(self):
        macos = "CHECK alpha: 1\nCHECK beta: ok\n"
        before = "CHECK alpha: 0\nCHECK beta: ok\n"
        after = "CHECK alpha: 1\nCHECK beta: ok\n"

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="x86_64")
        self.assertEqual(rc, 0)
        self.assertIn(
            "| Check | macOS (x86_64) | EdenOS before (x86_64) | EdenOS after (x86_64) | Match |",
            table,
        )
        self.assertIn("| alpha | 1 | 0 | 1 | PASS |", table)
        self.assertIn("| beta | ok | ok | ok | PASS |", table)

    def test_mismatch_in_after_exits_nonzero(self):
        macos = "CHECK alpha: 1\nCHECK beta: expected\n"
        before = "CHECK alpha: 0\nCHECK beta: wrong\n"
        after = "CHECK alpha: 1\nCHECK beta: still_wrong\n"

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="arm64")
        self.assertEqual(rc, 1)
        self.assertIn("| alpha | 1 | 0 | 1 | PASS |", table)
        self.assertIn("| beta | expected | wrong | still_wrong | DIFF |", table)

    def test_missing_check_in_after_exits_nonzero(self):
        macos = "CHECK alpha: 1\nCHECK beta: 2\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\n"

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="arm64")
        self.assertEqual(rc, 1)
        self.assertIn("| beta | 2 | missing | missing | MISSING |", table)

    def test_missing_check_in_before_only_passes_when_after_matches(self):
        macos = "CHECK alpha: 1\nCHECK beta: 2\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\nCHECK beta: 2\n"

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="arm64")
        self.assertEqual(rc, 0)
        self.assertIn("| beta | 2 | missing | 2 | PASS |", table)

    def test_extra_check_missing_on_macos_exits_nonzero(self):
        macos = "CHECK alpha: 1\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\nCHECK extra: 99\n"

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="arm64")
        self.assertEqual(rc, 1)
        self.assertIn("| extra | missing | missing | 99 | DIFF (missing on macOS) |", table)

    def test_freedom_exemption_allows_documented_difference(self):
        macos = "CHECK alpha: 1\nCHECK lockdown: denied\n"
        before = "CHECK alpha: 0\nCHECK lockdown: allowed\n"
        after = (
            "CHECK alpha: 1\n"
            "CHECK lockdown: allowed\n"
            "FREEDOM lockdown: no owner lockdown\n"
        )

        table, rc = compare_parity.compare_outputs(macos, before, after, arch="arm64")
        self.assertEqual(rc, 0)
        self.assertIn(
            "| lockdown | denied | allowed | allowed | FREEDOM (no owner lockdown) |",
            table,
        )

    def test_empty_macos_output_fails(self):
        table, rc = compare_parity.compare_outputs("no checks here\n", "", "")
        self.assertEqual(rc, 1)
        self.assertEqual(table, "")

    def test_macos_fail_value_fails_even_when_eden_matches(self):
        """Item 1: macOS FAIL or FAIL* must fail and show MACOS FAILED even if EdenOS matches."""
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "probe.macos-x86_64.txt"
            before_f = tdir / "before.txt"
            after_f = tdir / "after.txt"

            macos_f.write_text(
                "CHECK exact_fail: FAIL\nCHECK prefix_fail: FAIL (err=2)\nCHECK ok_one: PASS\n",
                encoding="utf-8",
            )
            before_f.write_text(
                "CHECK exact_fail: FAIL\nCHECK prefix_fail: FAIL (err=2)\nCHECK ok_one: PASS\n",
                encoding="utf-8",
            )
            after_f.write_text(
                "CHECK exact_fail: FAIL\nCHECK prefix_fail: FAIL (err=2)\nCHECK ok_one: PASS\n",
                encoding="utf-8",
            )

            p = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_f)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn("| exact_fail | FAIL | FAIL | FAIL | MACOS FAILED |", p.stdout)
            self.assertIn(
                "| prefix_fail | FAIL (err=2) | FAIL (err=2) | FAIL (err=2) | MACOS FAILED |",
                p.stdout,
            )
            self.assertIn("| ok_one | PASS | PASS | PASS | PASS |", p.stdout)

    def test_macos_fail_not_exempted_by_freedom(self):
        """Item 1: a failing macOS check is MACOS FAILED even if EdenOS-after has a FREEDOM line."""
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "macos.txt"
            before_f = tdir / "before.txt"
            after_f = tdir / "after.txt"

            macos_f.write_text("CHECK broken_probe: FAIL (bad setup)\n", encoding="utf-8")
            before_f.write_text("CHECK broken_probe: ok\n", encoding="utf-8")
            after_f.write_text(
                "CHECK broken_probe: ok\nFREEDOM broken_probe: ignored\n",
                encoding="utf-8",
            )

            p = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_f)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn("| broken_probe | FAIL (bad setup) | ok | ok | MACOS FAILED |", p.stdout)

    def test_eden_after_fail_value_fails_unless_freedom(self):
        """Item 1: EdenOS-after starting with FAIL must fail unless it has a FREEDOM line."""
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "macos.txt"
            before_f = tdir / "before.txt"
            after_fail = tdir / "after_fail.txt"
            after_free = tdir / "after_free.txt"

            macos_f.write_text("CHECK k1: PASS\n", encoding="utf-8")
            before_f.write_text("CHECK k1: FAIL (old)\n", encoding="utf-8")
            after_fail.write_text("CHECK k1: FAIL (still broken)\n", encoding="utf-8")
            after_free.write_text(
                "CHECK k1: FAIL (no lockdown)\nFREEDOM k1: owner allowed\n",
                encoding="utf-8",
            )

            p_fail = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_fail)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_fail.returncode, 1)
            self.assertIn(
                "| k1 | PASS | FAIL (old) | FAIL (still broken) | EDEN FAILED |",
                p_fail.stdout,
            )

            p_free = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_free)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_free.returncode, 0, p_free.stderr)
            self.assertIn(
                "| k1 | PASS | FAIL (old) | FAIL (no lockdown) | FREEDOM (owner allowed) |",
                p_free.stdout,
            )

    def test_duplicate_check_in_macos_fails_and_names_check(self):
        """Item 2: repeated CHECK name in macOS file must fail and name the check."""
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "macos.txt"
            before_f = tdir / "before.txt"
            after_f = tdir / "after.txt"

            macos_f.write_text(
                "CHECK dup_macos_key: 0\nCHECK dup_macos_key: 1\n",
                encoding="utf-8",
            )
            before_f.write_text("CHECK dup_macos_key: 0\n", encoding="utf-8")
            after_f.write_text("CHECK dup_macos_key: 1\n", encoding="utf-8")

            p = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_f)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn("dup_macos_key", p.stderr + p.stdout)

    def test_duplicate_check_in_eden_after_fails_and_names_check(self):
        """Item 2: repeated CHECK name in EdenOS-after file must fail and name the check."""
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "macos.txt"
            before_f = tdir / "before.txt"
            after_f = tdir / "after.txt"

            macos_f.write_text("CHECK dup_after_key: 1\n", encoding="utf-8")
            before_f.write_text("CHECK dup_after_key: 0\n", encoding="utf-8")
            after_f.write_text(
                "CHECK dup_after_key: 0\nCHECK dup_after_key: 1\n",
                encoding="utf-8",
            )

            p = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_f)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn("dup_after_key", p.stderr + p.stdout)

    def test_cli_invocation_match_mismatch_and_arch_heading(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "probe.macos-x86_64.txt"
            before_f = tdir / "before.txt"
            after_ok = tdir / "after_ok.txt"
            after_bad = tdir / "after_bad.txt"

            macos_f.write_text("CHECK k1: a|b\nCHECK k2: 42\n", encoding="utf-8")
            before_f.write_text("CHECK k1: err\n", encoding="utf-8")
            after_ok.write_text("CHECK k1: a|b\nCHECK k2: 42\n", encoding="utf-8")
            after_bad.write_text("CHECK k1: a|b\n", encoding="utf-8")

            p_ok = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_ok)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_ok.returncode, 0, p_ok.stderr)
            self.assertIn(
                "| Check | macOS (x86_64) | EdenOS before (x86_64) | EdenOS after (x86_64) | Match |",
                p_ok.stdout,
            )
            self.assertIn(r"| k1 | a\|b | err | a\|b | PASS |", p_ok.stdout)
            self.assertIn("| k2 | 42 | missing | 42 | PASS |", p_ok.stdout)

            p_explicit = subprocess.run(
                [
                    sys.executable,
                    str(SCRIPT_PATH),
                    "--arch",
                    "amd64",
                    str(macos_f),
                    str(before_f),
                    str(after_ok),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_explicit.returncode, 0, p_explicit.stderr)
            self.assertIn(
                "| Check | macOS (amd64) | EdenOS before (amd64) | EdenOS after (amd64) | Match |",
                p_explicit.stdout,
            )

            p_bad = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_bad)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_bad.returncode, 1)
            self.assertIn("| k2 | 42 | missing | missing | MISSING |", p_bad.stdout)


class MacosRefRunTests(unittest.TestCase):
    def _run_runner_with_mock_oracle(self, probe_output: str):
        """Run RUNNER_PATH end-to-end in a temp repo using a mock diff-oracle.sh that exits 0."""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tools" / "tests"
            tests.mkdir(parents=True)
            runner_copy = tests / "macos-ref-run.py"
            runner_copy.write_text(RUNNER_PATH.read_text(encoding="utf-8"), encoding="utf-8")

            probe = tests / "mock_probe.c"
            probe.write_text("/* EDEN-MACOS-REF: */\nint main(void) { return 0; }\n", encoding="utf-8")

            payload = tests / "mock_payload.txt"
            payload.write_text(probe_output, encoding="utf-8")

            oracle = tests / "diff-oracle.sh"
            oracle.write_text(
                "#!/bin/sh\n"
                "set -eu\n"
                "out=\"$3\"\n"
                f"cp '{payload}' \"$out\"\n"
                "exit 0\n",
                encoding="utf-8",
            )
            oracle.chmod(0o755)

            out_dir = root / "out"
            summary_path = root / "summary.md"
            env = os.environ.copy()
            env.update(
                {
                    "DISPATCH_PROBE": "mock_probe.c",
                    "OUT_DIR": str(out_dir),
                    "GITHUB_STEP_SUMMARY": str(summary_path),
                    "PROBE_TIMEOUT_S": "30",
                }
            )
            p = subprocess.run(
                [sys.executable, str(runner_copy)],
                cwd=str(root),
                env=env,
                capture_output=True,
                text=True,
                check=False,
            )
            summary = summary_path.read_text(encoding="utf-8") if summary_path.exists() else ""
            return p, summary

    def test_macos_ref_fail_check_with_exit_zero_fails_job(self):
        """Item 1: CHECK x: FAIL (or FAIL...) with exit 0 must fail macos-ref-run.py as MACOS FAILED."""
        p_exact, summary_exact = self._run_runner_with_mock_oracle("CHECK x: FAIL\n")
        self.assertEqual(
            p_exact.returncode,
            1,
            f"expected non-zero exit for CHECK x: FAIL with exit 0\nstdout:\n{p_exact.stdout}\nstderr:\n{p_exact.stderr}",
        )
        self.assertIn("MACOS FAILED", p_exact.stdout + summary_exact)
        self.assertIn("x", p_exact.stdout + summary_exact)

        p_prefix, summary_prefix = self._run_runner_with_mock_oracle(
            "CHECK ok_c: PASS\nCHECK bad_c: FAIL (bad fd)\n"
        )
        self.assertEqual(p_prefix.returncode, 1)
        self.assertIn("MACOS FAILED", p_prefix.stdout + summary_prefix)
        self.assertIn("bad_c", p_prefix.stdout + summary_prefix)

    def test_macos_ref_duplicate_check_fails_and_names_check(self):
        """Item 2: repeated CHECK name in macos-ref-run.py must fail and name the check."""
        p, summary = self._run_runner_with_mock_oracle("CHECK dup_run: 0\nCHECK dup_run: 1\n")
        self.assertEqual(
            p.returncode,
            1,
            f"expected non-zero exit for duplicate CHECK dup_run\nstdout:\n{p.stdout}\nstderr:\n{p.stderr}",
        )
        self.assertIn("dup_run", p.stdout + p.stderr + summary)

    def test_macos_ref_summary_includes_both_arches_and_not_run_reason(self):
        """Item 3: summary table shows arm64 + x86_64 and never hides x86_64 not-run reason."""
        env_info = {
            "product_name": "macOS",
            "product_version": "26.7.3",
            "build_version": "25G342",
            "arch": "arm64",
            "sdk_version": "26.5",
            "sdk_path": "/SDK",
            "clang": "Apple clang",
            "x86_64_supported": "no",
            "x86_64_detail": "Rosetta unavailable (no translator)",
        }
        arm_res = {
            "arch": "arm64",
            "ran": True,
            "status": "MACOS FAILED (bad_c)",
            "passed": False,
            "checks": [("ok_c", "1"), ("bad_c", "FAIL (oops)")],
            "duplicates": [],
            "failed_checks": ["bad_c"],
            "diag": "",
            "raw_file": "p.macos-arm64.txt",
        }
        x86_res = macos_ref_run.make_not_run_arch("x86_64", "Rosetta unavailable (no translator)")
        summary = macos_ref_run.build_summary(
            env_info=env_info,
            timeout_s=30,
            run_results=[
                {
                    "path": "tools/tests/p.c",
                    "flags": [],
                    "passed": False,
                    "arches": {"arm64": arm_res, "x86_64": x86_res},
                }
            ],
            not_run=[],
        )
        self.assertIn("| Check | macOS arm64 | macOS x86_64 |", summary)
        self.assertIn("| ok_c | 1 | not run (Rosetta unavailable (no translator)) |", summary)
        self.assertIn(
            "| bad_c | MACOS FAILED (FAIL (oops)) | not run (Rosetta unavailable (no translator)) |",
            summary,
        )


if __name__ == "__main__":
    unittest.main()
