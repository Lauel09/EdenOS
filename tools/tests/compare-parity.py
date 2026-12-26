#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Compare macOS reference, EdenOS-before, and EdenOS-after per-check outputs.

Reads CHECK <key>: <value> (and optional FREEDOM <key>: <reason>) lines in the
format defined by tools/tests/diff-oracle.sh and prints a Markdown table:

    | Check | macOS (<arch>) | EdenOS before (<arch>) | EdenOS after (<arch>) | Match |

Always compare the same architecture on both sides (arm64 with arm64;
x86_64/amd64 with amd64). Exits 0 iff:
  - macOS has at least one CHECK line,
  - neither macOS nor EdenOS-after contains duplicate CHECK names,
  - no macOS CHECK value is FAIL or starts with "FAIL",
  - no EdenOS-after CHECK value is FAIL or starts with "FAIL" (unless exempted
    by a FREEDOM line), and
  - every check matches between macOS and EdenOS-after (or has a FREEDOM line).

Runs on Linux and macOS using only the Python standard library.
"""

import argparse
import re
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

CHECK_RE = re.compile(r"^CHECK\s+([^:\s]+):\s*(.*)$")
FREEDOM_RE = re.compile(r"^FREEDOM\s+([^:\s]+):\s*(.*)$")
MISSING = "missing"


def is_fail_value(val: str) -> bool:
    """Return True when a CHECK value is FAIL or starts with 'FAIL'."""
    return val == "FAIL" or val.startswith("FAIL")


def infer_arch_from_name(path: Path) -> str:
    """Best-effort architecture label inferred from a reference filename."""
    name = path.name.lower()
    if "x86_64" in name or "amd64" in name:
        return "x86_64"
    if "arm64" in name or "aarch64" in name:
        return "arm64"
    return "unspecified"


def parse_checks(text: str) -> Tuple[Dict[str, str], List[str], Dict[str, str], List[str]]:
    """Parse CHECK and FREEDOM lines, preserving first-seen order and reporting duplicates."""
    checks: Dict[str, str] = {}
    order: List[str] = []
    freedoms: Dict[str, str] = {}
    duplicates: List[str] = []
    dup_seen = set()
    for raw in text.splitlines():
        line = raw.strip()
        m = CHECK_RE.match(line)
        if m:
            key, val = m.group(1), m.group(2).strip()
            if key in checks:
                if key not in dup_seen:
                    dup_seen.add(key)
                    duplicates.append(key)
            else:
                order.append(key)
                checks[key] = val
            continue
        mf = FREEDOM_RE.match(line)
        if mf:
            freedoms[mf.group(1)] = mf.group(2).strip()
    return checks, order, freedoms, duplicates


def load_checks(path: Path) -> Tuple[Dict[str, str], List[str], Dict[str, str], List[str]]:
    text = path.read_text(encoding="utf-8", errors="replace")
    return parse_checks(text)


def md_escape(value: str) -> str:
    """Escape cell contents so Markdown tables stay intact."""
    return value.replace("\\", "\\\\").replace("|", "\\|").replace("\r", "").replace("\n", " ")


def compare_outputs_detailed(
    macos_text: str,
    before_text: str,
    after_text: str,
    arch: Optional[str] = None,
) -> Tuple[str, int, List[str]]:
    """Build the Markdown comparison table and return (markdown, exit_code, errors)."""
    m_chk, m_ord, _, m_dups = parse_checks(macos_text)
    b_chk, b_ord, _, _ = parse_checks(before_text)
    a_chk, a_ord, a_free, a_dups = parse_checks(after_text)

    errors: List[str] = []
    if m_dups:
        errors.append(
            f"compare-parity: FAIL -- duplicate CHECK name(s) in macOS: {', '.join(m_dups)}"
        )
    if a_dups:
        errors.append(
            f"compare-parity: FAIL -- duplicate CHECK name(s) in EdenOS-after: {', '.join(a_dups)}"
        )
    if errors:
        return "", 1, errors

    if not m_chk:
        errors.append("compare-parity: FAIL -- macOS file has 0 'CHECK <key>: <val>' lines")
        return "", 1, errors

    arch_label = (arch or "unspecified").strip() or "unspecified"
    arch_esc = md_escape(arch_label)

    all_keys: List[str] = []
    seen = set()
    for seq in (m_ord, a_ord, b_ord):
        for key in seq:
            if key not in seen:
                seen.add(key)
                all_keys.append(key)

    lines = [
        f"| Check | macOS ({arch_esc}) | EdenOS before ({arch_esc}) | EdenOS after ({arch_esc}) | Match |",
        "|---|---|---|---|---|",
    ]
    failed = False

    for key in all_keys:
        in_m = key in m_chk
        in_b = key in b_chk
        in_a = key in a_chk

        m_val = m_chk[key] if in_m else MISSING
        b_val = b_chk[key] if in_b else MISSING
        a_val = a_chk[key] if in_a else MISSING

        if in_m and is_fail_value(m_val):
            match = "MACOS FAILED"
            failed = True
        elif in_a and is_fail_value(a_val):
            if in_m and key in a_free:
                reason = a_free[key]
                match = f"FREEDOM ({reason})" if reason else "FREEDOM"
            elif not in_m:
                match = "EDEN FAILED (missing on macOS)"
                failed = True
            else:
                match = "EDEN FAILED"
                failed = True
        elif in_m and in_a:
            if m_val == a_val:
                match = "PASS"
            elif key in a_free:
                reason = a_free[key]
                match = f"FREEDOM ({reason})" if reason else "FREEDOM"
            else:
                match = "DIFF"
                failed = True
        elif in_m and not in_a:
            if key in a_free:
                reason = a_free[key]
                match = f"FREEDOM ({reason})" if reason else "FREEDOM"
            else:
                match = "MISSING"
                failed = True
        elif not in_m and in_a:
            match = "DIFF (missing on macOS)"
            failed = True
        else:
            # Present only in EdenOS-before (removed check)
            match = "BEFORE ONLY"

        lines.append(
            f"| {md_escape(key)} | {md_escape(m_val)} | {md_escape(b_val)} "
            f"| {md_escape(a_val)} | {md_escape(match)} |"
        )

    return "\n".join(lines) + "\n", (1 if failed else 0), errors


def compare_outputs(
    macos_text: str,
    before_text: str,
    after_text: str,
    arch: Optional[str] = None,
) -> Tuple[str, int]:
    """Build the Markdown comparison table and return (markdown, exit_code)."""
    table, rc, _ = compare_outputs_detailed(macos_text, before_text, after_text, arch=arch)
    return table, rc


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Compare macOS reference, EdenOS-before, and EdenOS-after probe outputs per check. "
            "Always compare the same architecture on both sides (arm64 with arm64, x86_64/amd64 with amd64)."
        )
    )
    parser.add_argument(
        "--arch",
        default=None,
        help="Architecture label for the table heading (e.g. arm64, x86_64, amd64; default: inferred from macOS filename)",
    )
    parser.add_argument("macos", type=Path, help="macOS reference output file")
    parser.add_argument("eden_before", type=Path, help="EdenOS output before the change")
    parser.add_argument("eden_after", type=Path, help="EdenOS output after the change")
    args = parser.parse_args(argv)

    for label, path in (
        ("macOS", args.macos),
        ("EdenOS-before", args.eden_before),
        ("EdenOS-after", args.eden_after),
    ):
        if not path.is_file():
            print(f"compare-parity: {label} file not found: {path}", file=sys.stderr)
            return 2

    arch_label = args.arch if args.arch else infer_arch_from_name(args.macos)
    macos_text = args.macos.read_text(encoding="utf-8", errors="replace")
    before_text = args.eden_before.read_text(encoding="utf-8", errors="replace")
    after_text = args.eden_after.read_text(encoding="utf-8", errors="replace")

    table, rc, errors = compare_outputs_detailed(
        macos_text, before_text, after_text, arch=arch_label
    )
    for err in errors:
        print(err, file=sys.stderr)
    if table:
        sys.stdout.write(table)
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
