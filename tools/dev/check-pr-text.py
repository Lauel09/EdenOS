#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Check that a pull request text follows .github/PULL_REQUEST_TEMPLATE.md.

The text may have at most 250 words, not counting HTML comments, and must keep
every "## " heading of the template.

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


def headings(text):
    """Return the level-two headings, ignoring comments and fenced code."""
    found = []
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
        match = re.match(r"##[ \t]+(.+?)[ \t]*#*[ \t]*$", line)
        if fence is None and match:
            found.append(match.group(1))
    return found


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
