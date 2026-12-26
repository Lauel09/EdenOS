#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for Phase 2 dev workflow tools: prove-pr.sh, pr_audit_packet.py, pr-audit.sh."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DEV = REPO_ROOT / "tools" / "dev"
PROVE_PR = TOOLS_DEV / "prove-pr.sh"
PR_AUDIT = TOOLS_DEV / "pr-audit.sh"
PR_AUDIT_PACKET = TOOLS_DEV / "pr_audit_packet.py"


def run_cmd(cmd, cwd=None, env=None):
    return subprocess.run(
        cmd,
        cwd=cwd or str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        errors="replace",
    )


class TestPrAuditPacket(unittest.TestCase):
    def test_enclosing_function_extraction_not_whole_file(self):
        sys.path.insert(0, str(TOOLS_DEV))
        import pr_audit_packet as pap

        lines = [f"// header {i}" for i in range(1, 20)]
        lines += [
            "static int helper_a(int x) {",
            "    return x + 1;",
            "}",
            "",
            "int target_func(int y) {",
            "    int z = y * 2;",
            "    return z + 3;",
            "}",
            "",
            "int untouched_func(int w) {",
            "    return w - 5;",
            "}",
        ]
        src = "\n".join(lines) + "\n"
        # Hunk touches line 25 (inside target_func)
        fns = pap.extract_enclosing_functions(src, [(25, 1)], "sample.c")
        self.assertEqual(len(fns), 1)
        start, end, snippet = fns[0]
        self.assertIn("target_func", snippet)
        self.assertNotIn("helper_a", snippet)
        self.assertNotIn("untouched_func", snippet)
        self.assertLess(end - start, 10)

    def test_bluetooth_packets_extract_precommit_tickets_and_stay_bounded(self):
        for sha, expected_ticket, expected_upstream in [
            ("4be40f999", "BT-1", "ng_ubt"),
            ("da153959a", "BT-2", "Apache NimBLE"),
        ]:
            # Skip only if commit isn't present in a shallow clone
            chk = run_cmd(["git", "cat-file", "-e", f"{sha}^{{commit}}"])
            if chk.returncode != 0:
                self.skipTest(f"commit {sha} not in local git object store")
            with tempfile.TemporaryDirectory() as td:
                pkt_path = Path(td) / f"{sha}.md"
                meta_path = Path(td) / f"{sha}.json"
                res = run_cmd([
                    "python3", str(PR_AUDIT_PACKET),
                    "--repo", str(REPO_ROOT),
                    "--commit", sha,
                    "--out", str(pkt_path),
                    "--meta-json", str(meta_path),
                ])
                self.assertEqual(res.returncode, 0, res.stderr)
                pkt = pkt_path.read_text(encoding="utf-8")
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
                self.assertIn(expected_ticket, meta["ticket_ids"])
                self.assertIn(expected_upstream, pkt)
                self.assertGreater(meta["bytes"], 1000)
                self.assertGreater(meta["lines"], 50)
                self.assertIn("ticket says port, code is original", pkt)
                # Ensure diff --git headers did not leak into previous file blocks
                self.assertNotIn("\ndiff --git ", pkt)
                # Ensure prompt is generic (does not hardcode ng_ubt or NimBLE in rules)
                rules_part = pkt.split("AUDIT PACKET:", 1)[0]
                self.assertNotIn("ng_ubt", rules_part)
                self.assertNotIn("NimBLE", rules_part)

    def test_extra_context_extracts_exact_range(self):
        with tempfile.TemporaryDirectory() as td:
            pkt_path = Path(td) / "pkt.md"
            meta_path = Path(td) / "meta.json"
            res = run_cmd([
                "python3", str(PR_AUDIT_PACKET),
                "--repo", str(REPO_ROOT),
                "--commit", "HEAD",
                "--extra-context", "AGENTS.md:1-12",
                "--out", str(pkt_path),
                "--meta-json", str(meta_path),
            ])
            self.assertEqual(res.returncode, 0, res.stderr)
            pkt = pkt_path.read_text(encoding="utf-8")
            self.assertIn("### Extra Context: `AGENTS.md:1-12`", pkt)
            extra_sec = pkt.split("## 6. Requested Extra Context", 1)[1]
            self.assertIn("1: ", extra_sec)
            self.assertIn("12: ", extra_sec)
            self.assertNotIn("13: ", extra_sec)


class TestPrAuditShell(unittest.TestCase):
    def test_packet_only_prints_input_size_and_model_fields(self):
        with tempfile.TemporaryDirectory() as td:
            out_file = Path(td) / "audit.md"
            res = run_cmd([
                "sh", str(PR_AUDIT),
                "--commit", "HEAD",
                "--author", "gemini",
                "--auditor", "packet-only",
                "--out", str(out_file),
            ])
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn("Author model: gemini", res.stdout)
            self.assertIn("Auditor CLI:  packet-only", res.stdout)
            self.assertIn("Input size:", res.stdout)
            self.assertIn("bytes (", res.stdout)
            self.assertIn("est. tokens)", res.stdout)
            self.assertTrue(out_file.is_file())

    def test_rejects_missing_target_mode(self):
        res = run_cmd(["sh", str(PR_AUDIT), "--auditor", "packet-only"])
        self.assertEqual(res.returncode, 2)
        self.assertIn("specify exactly one", res.stderr)


class TestProvePr(unittest.TestCase):
    def test_rejects_vm_gate_without_boot_vm(self):
        res = run_cmd(["sh", str(PROVE_PR), "--vm-gate", "echo hi"])
        self.assertEqual(res.returncode, 2)
        self.assertIn("requires explicit --boot-vm", res.stderr)

    def test_rejects_empty_exempt_reason(self):
        res = run_cmd(["sh", str(PROVE_PR), "--exempt-base-fail", "   "])
        self.assertEqual(res.returncode, 2)
        self.assertIn("requires a non-empty reason", res.stderr)

    def test_requires_base_log_or_exemption_when_test_cmd_given(self):
        with tempfile.TemporaryDirectory() as td:
            res = run_cmd([
                "sh", str(PROVE_PR),
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "echo CHECK demo: PASS",
                "--out", td,
            ])
            self.assertEqual(res.returncode, 1)
            self.assertIn("FAIL [base-fail-proof]", res.stdout)
            summary = (Path(td) / "SUMMARY.md").read_text(encoding="utf-8")
            self.assertIn("DISABLED (default; no VM booted)", summary)

    def test_passes_with_base_log_and_parity_table_and_no_vm(self):
        with tempfile.TemporaryDirectory() as td:
            base_log = Path(td) / "base.log"
            macos_log = Path(td) / "macos.log"
            base_log.write_text("CHECK alpha: FAIL\nFAILS=1\n", encoding="utf-8")
            macos_log.write_text("CHECK alpha: PASS\n", encoding="utf-8")
            out_dir = Path(td) / "out"
            res = run_cmd([
                "sh", str(PROVE_PR),
                "--skip-format", "--skip-verify-code",
                "--target-cmd", "echo built targeted unit",
                "--test-cmd", "echo CHECK alpha: PASS",
                "--base-log", str(base_log),
                "--macos-log", str(macos_log),
                "--out", str(out_dir),
            ])
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertIn("PASS [target-build-1]", res.stdout)
            self.assertIn("PASS [base-fail-proof]", res.stdout)
            self.assertIn("SKIP [vm-gate] no VM booted", res.stdout)
            parity_md = (out_dir / "parity-table.md").read_text(encoding="utf-8")
            self.assertIn("| alpha | PASS | FAIL | PASS | PASS |", parity_md)

    def test_passes_with_exemption_for_docs_or_refactor(self):
        with tempfile.TemporaryDirectory() as td:
            res = run_cmd([
                "sh", str(PROVE_PR),
                "--skip-format", "--skip-verify-code",
                "--test-cmd", "echo ok",
                "--exempt-base-fail", "docs and workflow tooling only",
                "--out", td,
            ])
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertIn("PASS [base-fail-proof] EXEMPT", res.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
