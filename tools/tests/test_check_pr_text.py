#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for tools/dev/check-pr-text.py (stdlib only, host-only)."""

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "dev" / "check-pr-text.py"
spec = importlib.util.spec_from_file_location("check_pr_text", SCRIPT)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

TEMPLATE = "## What changes\n\n<!-- ## Hidden -->\n\n## Why\n"
GOOD = "## What changes\n\n- One point.\n\n## Why\n\nIt was broken.\n"


class CheckPrText(unittest.TestCase):
    def test_good_text(self):
        self.assertEqual(mod.check(GOOD, TEMPLATE), [])

    def test_limit_is_inclusive(self):
        pad = mod.MAX_WORDS - mod.count_words(GOOD)
        self.assertEqual(mod.check(GOOD + "word " * pad, TEMPLATE), [])
        problems = mod.check(GOOD + "word " * (pad + 1), TEMPLATE)
        self.assertEqual(len(problems), 1)
        self.assertIn("251 words", problems[0])

    def test_comments_and_marks_are_not_words(self):
        self.assertEqual(mod.count_words("<!-- a b\nc --> - [ ] ## | one two"), 2)

    def test_unclosed_comment_still_counts(self):
        self.assertEqual(mod.count_words("<!-- one two"), 2)

    def test_missing_heading_is_named(self):
        self.assertEqual(mod.check("## What changes\n", TEMPLATE), ["Missing headings: ## Why"])

    def test_heading_in_comment_or_code_does_not_count(self):
        for hidden in ("<!--\n## Why\n-->", "```\n## Why\n```", "~~~text\n## Why\n~~~",
                       "````\n```\n## Why\n````"):
            self.assertEqual(len(mod.check("## What changes\n" + hidden, TEMPLATE)), 1, hidden)

    def test_windows_line_ends_and_case(self):
        self.assertEqual(mod.check(GOOD.replace("\n", "\r\n").replace("Why", "why"), TEMPLATE), [])

    def test_repository_template_keeps_its_headings(self):
        text = mod.TEMPLATE.read_text(encoding="utf-8")
        self.assertEqual(mod.check(text, text), [])
        self.assertEqual(len(mod.headings(text)), 6)
        self.assertTrue(mod.has_parity_table(text))

    def test_parity_table_enforced_when_in_template(self):
        tpl = (
            "## What changes\n\n## Tests\n\n"
            "| Check | Before (EdenOS) | After (EdenOS) | Host (macOS) |\n"
            "| --- | --- | --- | --- |\n"
            "| x | FAIL | PASS | PASS |\n"
        )
        ok_body = (
            "## What changes\n\nFix.\n\n## Tests\n\n"
            "| Check | Before (EdenOS) | After (EdenOS) | Host (macOS) |\n"
            "| --- | --- | --- | --- |\n"
            "| probe | FAIL | PASS | PASS |\n"
        )
        compare_body = (
            "## What changes\n\nFix.\n\n## Tests\n\n"
            "| Check | macOS (arm64) | EdenOS before (arm64) | EdenOS after (arm64) | Match |\n"
            "| --- | --- | --- | --- | --- |\n"
            "| probe | PASS | FAIL | PASS | YES |\n"
        )
        self.assertEqual(mod.check(ok_body, tpl), [])
        self.assertEqual(mod.check(compare_body, tpl), [])
        missing = mod.check("## What changes\n\nFix.\n\n## Tests\n\nPASS.\n", tpl)
        self.assertEqual(len(missing), 1)
        self.assertIn("Before/After/Host", missing[0])
        empty_row = (
            "## What changes\n\nFix.\n\n## Tests\n\n"
            "| Check | Before (EdenOS) | After (EdenOS) | Host (macOS) |\n"
            "| --- | --- | --- | --- |\n"
            "| | | | |\n"
        )
        self.assertEqual(len(mod.check(empty_row, tpl)), 1)
        hidden = (
            "## What changes\n\nFix.\n\n## Tests\n\n```\n"
            "| Check | Before (EdenOS) | After (EdenOS) | Host (macOS) |\n"
            "| --- | --- | --- | --- |\n"
            "| probe | FAIL | PASS | PASS |\n```\n"
        )
        self.assertEqual(len(mod.check(hidden, tpl)), 1)

    def test_event_file(self):
        full = mod.TEMPLATE.read_text(encoding="utf-8")
        for body, code in ((full, 0), ("", 1), (None, 1)):
            with tempfile.TemporaryDirectory() as tmp:
                event = Path(tmp) / "event.json"
                event.write_text(json.dumps({"pull_request": {"body": body}}), encoding="utf-8")
                run = subprocess.run([sys.executable, "-I", str(SCRIPT), "--event", str(event)],
                                     capture_output=True, text=True)
            self.assertEqual(run.returncode, code, run.stdout + run.stderr)
            self.assertEqual("::error::" in run.stdout, code == 1)


if __name__ == "__main__":
    unittest.main()
