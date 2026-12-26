#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for Phase 2 dev workflow tools: prove-pr.sh, pr_audit_packet.py, pr-audit.sh."""

import json
import os
import shutil
import stat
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


def init_temp_repo(td: str) -> Path:
    """Create a minimal self-contained git repo with base + feature commit."""
    repo = Path(td) / "repo"
    repo.mkdir()
    run_cmd(["git", "init", "-b", "main"], cwd=str(repo))
    run_cmd(["git", "config", "user.name", "Test User"], cwd=str(repo))
    run_cmd(["git", "config", "user.email", "test@example.com"], cwd=str(repo))

    # Copy minimal tools needed by prove-pr.sh and pr_audit_packet.py
    (repo / "tools" / "dev").mkdir(parents=True)
    (repo / "tools" / "fleet").mkdir(parents=True)
    (repo / "tools" / "tests").mkdir(parents=True)
    for rel in [
        "tools/dev/anti-cheat-lint.py",
        "tools/dev/prove-pr.sh",
        "tools/dev/pr-audit.sh",
        "tools/dev/pr_audit_packet.py",
        "tools/fleet/check-format.sh",
        "tools/tests/compare-parity.py",
    ]:
        src = REPO_ROOT / rel
        if src.is_file():
            shutil.copy2(src, repo / rel)
    verify_src = REPO_ROOT / "tools" / "dev" / "pr_audit_verify.py"
    if verify_src.is_file():
        shutil.copy2(verify_src, repo / "tools" / "dev" / "pr_audit_verify.py")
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


def make_fake_claude(bin_dir: Path, script_body: str) -> Path:
    """Create a fake `claude` CLI executable in bin_dir."""
    bin_dir.mkdir(parents=True, exist_ok=True)
    p = bin_dir / "claude"
    p.write_text("#!/usr/bin/env python3\n" + script_body, encoding="utf-8")
    p.chmod(p.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return p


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
                self.assertNotIn("\ndiff --git ", pkt)
                rules_part = pkt.split("AUDIT PACKET:", 1)[0]
                self.assertNotIn("ng_ubt", rules_part)
                self.assertNotIn("NimBLE", rules_part)

    def test_extra_context_extracts_exact_range_in_temp_repo(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            (repo / "src" / "math_util.py").write_text(
                "def add(a, b):\n    return a + b\n", encoding="utf-8"
            )
            run_cmd(["git", "add", "src/math_util.py"], cwd=str(repo))
            run_cmd(["git", "commit", "-m", "fix add"], cwd=str(repo))

            pkt_path = Path(td) / "pkt.md"
            meta_path = Path(td) / "meta.json"
            res = run_cmd([
                "python3", str(PR_AUDIT_PACKET),
                "--repo", str(repo),
                "--commit", "HEAD",
                "--extra-context", "README.md:5-12",
                "--out", str(pkt_path),
                "--meta-json", str(meta_path),
            ])
            self.assertEqual(res.returncode, 0, res.stderr)
            pkt = pkt_path.read_text(encoding="utf-8")
            self.assertIn("### Extra Context: `README.md:5-12`", pkt)
            extra_sec = pkt.split("## 6. Requested Extra Context", 1)[1]
            self.assertIn("5: line 5", extra_sec)
            self.assertIn("12: line 12", extra_sec)
            self.assertNotIn("4: line 4", extra_sec)
            self.assertNotIn("13: line 13", extra_sec)


class TestPrAuditShell(unittest.TestCase):
    def _run_with_fake_claude(self, repo: Path, fake_script: str, extra_args=None):
        with tempfile.TemporaryDirectory() as td:
            bin_dir = Path(td) / "bin"
            make_fake_claude(bin_dir, fake_script)
            out_file = Path(td) / "audit.md"
            env = os.environ.copy()
            env["PATH"] = f"{bin_dir}:{env.get('PATH', '')}"
            cmd = [
                "sh", str(repo / "tools" / "dev" / "pr-audit.sh"),
                "--commit", "HEAD",
                "--author", "gemini",
                "--auditor", "claude",
                "--out", str(out_file),
            ] + (extra_args or [])
            res = run_cmd(cmd, cwd=str(repo), env=env)
            report = out_file.read_text(encoding="utf-8") if out_file.is_file() else ""
            return res, report

    def _make_small_commit_repo(self, td: str) -> Path:
        repo = init_temp_repo(td)
        (repo / "src" / "math_util.py").write_text(
            "def add(a, b):\n    return a + b\n", encoding="utf-8"
        )
        run_cmd(["git", "add", "src/math_util.py"], cwd=str(repo))
        run_cmd(["git", "commit", "-m", "fix add"], cwd=str(repo))
        return repo

    def test_packet_only_prints_input_size_and_model_fields(self):
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            out_file = Path(td) / "audit.md"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "pr-audit.sh"),
                "--commit", "HEAD",
                "--author", "gemini",
                "--auditor", "packet-only",
                "--out", str(out_file),
            ], cwd=str(repo))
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

    def test_verdict_exit_codes_and_markdown_wrappers(self):
        cases = [
            ("explicit pass", "VERDICT: PASS\nFINDINGS:\n- none\nNEED_MORE_CONTEXT:\n- none\nSUMMARY:\nClean.\n", 0, None),
            ("markdown pass", "**VERDICT: PASS**\nFINDINGS:\n- none\nNEED_MORE_CONTEXT:\n- none\nSUMMARY:\nClean.\n", 0, None),
            ("markdown fail", "**VERDICT: FAIL**\nFINDINGS:\n- [correctness-or-safety-bug] src/math_util.py:2 | quote: \"return a + b\" — Demo.\nNEED_MORE_CONTEXT:\n- none\nSUMMARY:\nFail.\n", 1, None),
            ("need more context", "VERDICT: NEED_MORE_CONTEXT\nFINDINGS:\n- none\nNEED_MORE_CONTEXT:\n- src/math_util.py:1-2\nSUMMARY:\nNeed lines.\n", 2, "INCOMPLETE"),
            ("empty reply", "", 2, "INCOMPLETE"),
            ("refusal without verdict", "I cannot audit this change because of policy.\n", 2, "INCOMPLETE"),
            ("missing verdict", "FINDINGS:\n- none\nSUMMARY:\nLooks okay.\n", 2, "INCOMPLETE"),
            ("conflicting verdicts", "VERDICT: PASS\nVERDICT: FAIL\nSUMMARY:\nConfused.\n", 2, "INCOMPLETE"),
        ]
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            for name, reply, want_rc, want_token in cases:
                with self.subTest(case=name):
                    script = (
                        "import json, sys\n"
                        "if '--version' in sys.argv: print('fake-claude 1.0'); sys.exit(0)\n"
                        f"print(json.dumps({{'model': 'fake-opus', 'result': {reply!r}}}))\n"
                    )
                    res, _ = self._run_with_fake_claude(repo, script)
                    self.assertEqual(res.returncode, want_rc, f"{name}: out={res.stdout} err={res.stderr}")
                    if want_token:
                        self.assertIn(want_token, res.stdout + res.stderr, name)

    def test_cli_error_exits_2_incomplete(self):
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            script = (
                "import sys\n"
                "if '--version' in sys.argv: print('fake-claude 1.0'); sys.exit(0)\n"
                "sys.stderr.write('simulated API failure\\n')\n"
                "sys.exit(1)\n"
            )
            res, _ = self._run_with_fake_claude(repo, script)
            self.assertEqual(res.returncode, 2, res.stdout + res.stderr)
            self.assertIn("INCOMPLETE", res.stdout + res.stderr)

    def test_timeout_stops_process_and_exits_2(self):
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            script = (
                "import sys, time\n"
                "if '--version' in sys.argv: print('fake-claude 1.0'); sys.exit(0)\n"
                "time.sleep(30)\n"
            )
            res, _ = self._run_with_fake_claude(repo, script, extra_args=["--timeout", "1"])
            self.assertEqual(res.returncode, 2, res.stdout + res.stderr)
            self.assertIn("INCOMPLETE", res.stdout + res.stderr)
            self.assertIn("timed out", (res.stdout + res.stderr).lower())

    def test_cut_diff_blocks_pass_until_supplied_via_extra_context(self):
        with tempfile.TemporaryDirectory() as td:
            repo = init_temp_repo(td)
            # Create a 340-line new file (> MAX_DIFF_LINES_PER_FILE=260)
            big_lines = [f"int v_{i} = {i};" for i in range(1, 341)]
            (repo / "src" / "big.c").write_text("\n".join(big_lines) + "\n", encoding="utf-8")
            run_cmd(["git", "add", "src/big.c"], cwd=str(repo))
            run_cmd(["git", "commit", "-m", "add big file"], cwd=str(repo))

            pass_script = (
                "import json, sys\n"
                "if '--version' in sys.argv: print('fake-claude 1.0'); sys.exit(0)\n"
                "print(json.dumps({'model': 'fake-opus', 'result': 'VERDICT: PASS\\nFINDINGS:\\n- none\\nNEED_MORE_CONTEXT:\\n- none\\nSUMMARY:\\nClean.'}))\n"
            )
            # Without supplying the omitted range, PASS must be blocked (exit 2 + INCOMPLETE + range listed)
            res1, report1 = self._run_with_fake_claude(repo, pass_script)
            self.assertEqual(res1.returncode, 2, res1.stdout + res1.stderr)
            self.assertIn("INCOMPLETE", res1.stdout + report1)
            self.assertIn("src/big.c:", res1.stdout + report1)

            # Once supplied via --extra-context covering the omitted tail, PASS exits 0
            res2, _ = self._run_with_fake_claude(
                repo, pass_script, extra_args=["--extra-context", "src/big.c:250-340"]
            )
            self.assertEqual(res2.returncode, 0, res2.stdout + res2.stderr)

    def test_quote_verification_marks_mismatched_and_missing_quotes_unverified(self):
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            reply = (
                "VERDICT: FAIL\n"
                "FINDINGS:\n"
                "- [correctness-or-safety-bug] src/math_util.py:2 | quote: \"return a + b\" — Verified real line.\n"
                "- [correctness-or-safety-bug] src/math_util.py:2 | quote: \"return a * 999\" — Hallucinated quote.\n"
                "- [scope-or-rule-violation] src/math_util.py:1 — Missing quote entirely.\n"
                "NEED_MORE_CONTEXT:\n- none\n"
                "SUMMARY:\nMixed findings.\n"
            )
            script = (
                "import json, sys\n"
                "if '--version' in sys.argv: print('fake-claude 1.0'); sys.exit(0)\n"
                f"print(json.dumps({{'model': 'fake-opus', 'result': {reply!r}}}))\n"
            )
            res, report = self._run_with_fake_claude(repo, script)
            self.assertEqual(res.returncode, 1, res.stdout + res.stderr)
            lines = [ln for ln in report.splitlines() if ln.startswith("- [")]
            self.assertEqual(len(lines), 3, report)
            self.assertNotIn("UNVERIFIED", lines[0])
            self.assertIn("UNVERIFIED", lines[1])
            self.assertIn("UNVERIFIED", lines[2])

    def test_author_claude_defaults_to_sandboxed_agy_and_parses_json(self):
        with tempfile.TemporaryDirectory() as td:
            repo = self._make_small_commit_repo(td)
            bin_dir = Path(td) / "bin"
            bin_dir.mkdir(parents=True, exist_ok=True)
            fake_agy = bin_dir / "agy"
            fake_agy.write_text(
                "#!/usr/bin/env python3\n"
                "import json, sys\n"
                "if '--version' in sys.argv: print('1.6.4-test'); sys.exit(0)\n"
                "assert '--sandbox' in sys.argv, sys.argv\n"
                "assert '--mode' in sys.argv and 'plan' in sys.argv, sys.argv\n"
                "assert '-p' in sys.argv, sys.argv\n"
                "p_idx = sys.argv.index('-p')\n"
                "pkt = sys.argv[p_idx + 1]\n"
                "assert 'return a + b' in pkt, 'packet missing from -p arg'\n"
                "reply = 'VERDICT: PASS\\nFINDINGS:\\n- none\\nNEED_MORE_CONTEXT:\\n- none\\nSUMMARY:\\nOK.'\n"
                "print(json.dumps({'status': 'SUCCESS', 'response': reply}))\n",
                encoding="utf-8",
            )
            fake_agy.chmod(fake_agy.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
            out_file = Path(td) / "agy-audit.md"
            env = os.environ.copy()
            env["PATH"] = f"{bin_dir}:{env.get('PATH', '')}"
            res = run_cmd([
                "sh", str(repo / "tools" / "dev" / "pr-audit.sh"),
                "--commit", "HEAD",
                "--author", "claude",
                "--out", str(out_file),
            ], cwd=str(repo), env=env)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertIn("Auditor CLI:  agy", res.stdout)
            self.assertIn("Audit status: PASS", res.stdout)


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
