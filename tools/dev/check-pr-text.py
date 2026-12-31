#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Check that a pull request text follows .github/PULL_REQUEST_TEMPLATE.md.

The text may have at most 250 words, not counting HTML comments, must keep
every "## " heading of the template, and must include a Markdown table with
Before, After, and Host/macOS columns (when required by the template).

Usage:
  check-pr-text.py FILE            a Markdown file, or - for standard input
  check-pr-text.py --event FILE    a GitHub pull_request event (JSON)
"""

import argparse
import json
import re
import sys
from pathlib import Path

MAX_WORDS = 250
TEMPLATE = Path(__file__).resolve().parents[2] / ".github" / "PULL_REQUEST_TEMPLATE.md"


def strip_comments(text):
    return re.sub(r"<!--.*?-->", " ", text, flags=re.DOTALL)


def count_words(text):
    """Count the space-separated parts that hold at least one letter or digit."""
    return sum(1 for part in strip_comments(text).split() if any(c.isalnum() for c in part))


def _uncommented_non_code_lines(text):
    """Yield lines outside HTML comments and fenced code blocks."""
    fence = None
    for line in strip_comments(text).splitlines():
        mark = re.match(r" {0,3}(`{3,}|~{3,})(.*)$", line)
        if mark:
            run, rest = mark.groups()
            if fence is None:
                fence = run
            elif run[0] == fence[0] and len(run) >= len(fence) and not rest.strip():
                fence = None
            continue
        if fence is None:
            yield line


def headings(text):
    """Return the level-two headings, ignoring comments and fenced code."""
    found = []
    for line in _uncommented_non_code_lines(text):
        match = re.match(r"##[ \t]+(.+?)[ \t]*#*[ \t]*$", line)
        if match:
            found.append(match.group(1))
    return found


def _split_table_row(line):
    stripped = line.strip()
    if "|" not in stripped:
        return None
    if stripped.startswith("|"):
        stripped = stripped[1:]
    if stripped.endswith("|"):
        stripped = stripped[:-1]
    cells = [c.strip() for c in stripped.split("|")]
    return cells if len(cells) >= 3 else None


def _is_separator_row(cells):
    return all(re.fullmatch(r":?-{3,}:?", c) for c in cells)


_RESULT_CELL_RE = re.compile(
    r"^(?:\d+\s*/\s*\d+|not\s+run|n/a(?:\s*\([^)]+\))?)$",
    re.IGNORECASE,
)


def _valid_result_cell(cell):
    return bool(_RESULT_CELL_RE.match(cell.strip()))


def has_parity_table(text):
    """Return True if text has a Markdown table with macOS/Host, Before, and After columns
    where every data row uses `checks / failures`, `not run`, or `n/a (...)`."""
    lines = list(_uncommented_non_code_lines(text))
    for i in range(len(lines) - 2):
        hdr = _split_table_row(lines[i])
        if not hdr:
            continue
        sep = _split_table_row(lines[i + 1])
        if not sep or len(sep) != len(hdr) or not _is_separator_row(sep):
            continue
        joined = [c.casefold() for c in hdr]
        before_cols = [idx for idx, c in enumerate(joined) if "before" in c]
        after_cols = [idx for idx, c in enumerate(joined) if "after" in c]
        host_cols = [idx for idx, c in enumerate(joined) if "host" in c or "macos" in c]
        if not (before_cols and after_cols and host_cols):
            continue
        req_cols = {before_cols[0], after_cols[0], host_cols[0]}
        row_count = 0
        all_valid = True
        j = i + 2
        while j < len(lines):
            row = _split_table_row(lines[j])
            if not row or len(row) != len(hdr):
                break
            row_count += 1
            if not any(ch.isalnum() for ch in row[0]):
                all_valid = False
                break
            for col in req_cols:
                if not _valid_result_cell(row[col]):
                    all_valid = False
                    break
            if not all_valid:
                break
            j += 1
        if row_count >= 1 and all_valid:
            return True
    return False


def check(body, template):
    """Return a list of problems; empty when the text is fine."""
    required = headings(template)
    if not required:
        raise ValueError("the template has no headings")
    problems = []
    words = count_words(body)
    if words > MAX_WORDS:
        problems.append(
            f"The text has {words} words; the limit is {MAX_WORDS}. "
            "Move logs, tables and long evidence to a comment and link to it."
        )
    present = {h.casefold() for h in headings(body)}
    missing = [h for h in required if h.casefold() not in present]
    if missing:
        problems.append("Missing headings: " + ", ".join(f"## {h}" for h in missing))
    if has_parity_table(template) and not has_parity_table(body):
        problems.append(
            "Missing valid | Test | macOS | EdenOS before | EdenOS after | table "
            "(each result cell must be `checks / failures`, `not run`, or `n/a (...)`)."
        )
    return problems


def main():
    parser = argparse.ArgumentParser(description="Check a pull request text.")
    parser.add_argument("file", help="Markdown file, or - for standard input")
    parser.add_argument("--event", action="store_true", help="FILE is a GitHub event")
    args = parser.parse_args()

    raw = sys.stdin.read() if args.file == "-" else Path(args.file).read_text(encoding="utf-8")
    body = (json.loads(raw)["pull_request"]["body"] or "") if args.event else raw
    problems = check(body, TEMPLATE.read_text(encoding="utf-8"))
    for problem in problems:
        print(f"::error::{problem}" if args.event else f"FAIL: {problem}")
    if not problems:
        print(f"PASS: {count_words(body)} of {MAX_WORDS} words, all headings present")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
