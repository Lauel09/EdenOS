#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for tools/tests/compare-parity.py (stdlib only)."""

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parent
SCRIPT_PATH = TESTS_DIR / "compare-parity.py"

SPEC = importlib.util.spec_from_file_location("compare_parity", SCRIPT_PATH)
assert SPEC and SPEC.loader
compare_parity = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(compare_parity)


class CompareParityTests(unittest.TestCase):
    def test_exact_match_and_before_fix_progression(self):
        macos = "CHECK alpha: 1\nCHECK beta: ok\n"
        before = "CHECK alpha: 0\nCHECK beta: ok\n"
        after = "CHECK alpha: 1\nCHECK beta: ok\n"

        table, rc = compare_parity.compare_outputs(macos, before, after)
        self.assertEqual(rc, 0)
        self.assertIn("| Check | macOS | EdenOS before | EdenOS after | Match |", table)
        self.assertIn("| alpha | 1 | 0 | 1 | PASS |", table)
        self.assertIn("| beta | ok | ok | ok | PASS |", table)

    def test_mismatch_in_after_exits_nonzero(self):
        macos = "CHECK alpha: 1\nCHECK beta: expected\n"
        before = "CHECK alpha: 0\nCHECK beta: wrong\n"
        after = "CHECK alpha: 1\nCHECK beta: still_wrong\n"

        table, rc = compare_parity.compare_outputs(macos, before, after)
        self.assertEqual(rc, 1)
        self.assertIn("| alpha | 1 | 0 | 1 | PASS |", table)
        self.assertIn("| beta | expected | wrong | still_wrong | DIFF |", table)

    def test_missing_check_in_after_exits_nonzero(self):
        macos = "CHECK alpha: 1\nCHECK beta: 2\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\n"

        table, rc = compare_parity.compare_outputs(macos, before, after)
        self.assertEqual(rc, 1)
        self.assertIn("| beta | 2 | missing | missing | MISSING |", table)

    def test_missing_check_in_before_only_passes_when_after_matches(self):
        macos = "CHECK alpha: 1\nCHECK beta: 2\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\nCHECK beta: 2\n"

        table, rc = compare_parity.compare_outputs(macos, before, after)
        self.assertEqual(rc, 0)
        self.assertIn("| beta | 2 | missing | 2 | PASS |", table)

    def test_extra_check_missing_on_macos_exits_nonzero(self):
        macos = "CHECK alpha: 1\n"
        before = "CHECK alpha: 1\n"
        after = "CHECK alpha: 1\nCHECK extra: 99\n"

        table, rc = compare_parity.compare_outputs(macos, before, after)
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

        table, rc = compare_parity.compare_outputs(macos, before, after)
        self.assertEqual(rc, 0)
        self.assertIn(
            "| lockdown | denied | allowed | allowed | FREEDOM (no owner lockdown) |",
            table,
        )

    def test_empty_macos_output_fails(self):
        table, rc = compare_parity.compare_outputs("no checks here\n", "", "")
        self.assertEqual(rc, 1)
        self.assertEqual(table, "")

    def test_cli_invocation_match_and_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp)
            macos_f = tdir / "macos.txt"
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
            self.assertIn(r"| k1 | a\|b | err | a\|b | PASS |", p_ok.stdout)
            self.assertIn("| k2 | 42 | missing | 42 | PASS |", p_ok.stdout)

            p_bad = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(macos_f), str(before_f), str(after_bad)],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(p_bad.returncode, 1)
            self.assertIn("| k2 | 42 | missing | missing | MISSING |", p_bad.stdout)


if __name__ == "__main__":
    unittest.main()
