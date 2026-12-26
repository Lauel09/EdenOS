#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Process-group timeout runner, strict verdict parser, cut-diff guard, and exact-quote verifier for pr-audit.sh."""

import argparse
import json
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, List, Optional, Tuple


# Matches VERDICT lines even when wrapped in Markdown (**, __, `, #, >, -)
VERDICT_LINE_RE = re.compile(
    r"^(?:[\s>*#_`-]*)(?:VERDICT)\s*:\s*[\s*_`]*\b(PASS|FAIL|NEED_MORE_CONTEXT)\b[\s*_`]*$",
    re.IGNORECASE,
)

# Matches a finding line: - [<type>] <file>:<line[-end]> ...
FINDING_LINE_RE = re.compile(
    r"^(\s*-\s*\[([^\]]+)\]\s+`?([A-Za-z0-9_./-]+):(\d+)(?:-(\d+))?`?)(.*)$"
)

# Matches quote: "..." (including inner quotes before — / -- / EOL) or '...' or `...`
QUOTE_RE = re.compile(
    r"""quote\s*:\s*(?:"(.+?)"(?=\s*(?:—|--|\||$))|"([^"\n]+)"|'([^'\n]+)'|`([^`\n]+)`)""",
    re.IGNORECASE,
)


def cmd_run(args: argparse.Namespace) -> int:
    """Execute review command with strict process-group timeout enforcement."""
    cmd = args.cmd
    if cmd and cmd[0] == "--":
        cmd = cmd[1:]
    if not cmd:
        sys.stderr.write("INCOMPLETE: no review command given\n")
        return 2

    with open(args.stdin_file, "rb") as fin, open(args.stdout_file, "wb") as fout, open(
        args.stderr_file, "wb"
    ) as ferr:
        proc = subprocess.Popen(
            cmd,
            stdin=fin,
            stdout=fout,
            stderr=ferr,
            cwd=args.cwd or None,
            start_new_session=True,
        )
        try:
            rc = proc.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            time.sleep(0.5)
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                try:
                    proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    pass
            sys.stderr.write(
                f"INCOMPLETE: review command timed out after {args.timeout}s and was stopped.\n"
            )
            return 2

    if rc != 0:
        err_text = Path(args.stderr_file).read_text(encoding="utf-8", errors="replace").strip()
        sys.stderr.write(f"INCOMPLETE: review command exited {rc}\n")
        if err_text:
            for ln in err_text.splitlines()[:20]:
                sys.stderr.write(f"  {ln}\n")
        return 2
    return 0


def parse_verdict(text: str) -> Tuple[str, str]:
    """Return (status, reason) where status in {'PASS', 'FAIL', 'INCOMPLETE'}."""
    if not text or not text.strip():
        return ("INCOMPLETE", "empty reply")

    found: List[str] = []
    for line in text.splitlines():
        m = VERDICT_LINE_RE.match(line.strip())
        if m:
            found.append(m.group(1).upper())

    if not found:
        return ("INCOMPLETE", "missing explicit VERDICT line (possible refusal or malformed reply)")

    unique = set(found)
    if len(unique) > 1:
        return ("INCOMPLETE", f"conflicting verdicts: {', '.join(sorted(unique))}")

    verdict = found[0]
    if verdict == "PASS":
        return ("PASS", "explicit VERDICT: PASS")
    if verdict == "FAIL":
        return ("FAIL", "explicit VERDICT: FAIL")
    return ("INCOMPLETE", "reviewer requested NEED_MORE_CONTEXT")


def load_file_lines(
    repo: str,
    head_rev: Optional[str],
    upstream_root: Optional[str],
    relpath: str,
    cache: Dict[str, Optional[List[str]]],
) -> Optional[List[str]]:
    if relpath in cache:
        return cache[relpath]

    text: Optional[str] = None
    if head_rev:
        p = subprocess.run(
            ["git", "-C", repo, "show", f"{head_rev}:{relpath}"],
            capture_output=True,
            text=True,
            errors="replace",
        )
        if p.returncode == 0:
            text = p.stdout

    if text is None:
        cand = Path(repo) / relpath
        if cand.is_file():
            text = cand.read_text(encoding="utf-8", errors="replace")

    if text is None and upstream_root:
        rel_up = relpath
        if rel_up.startswith("upstream-src/"):
            rel_up = rel_up[len("upstream-src/") :]
        cand_up = Path(upstream_root) / rel_up
        if cand_up.is_file():
            text = cand_up.read_text(encoding="utf-8", errors="replace")

    lines = text.splitlines() if text is not None else None
    cache[relpath] = lines
    return lines


def verify_finding_quotes(
    text: str, repo: str, head_rev: Optional[str], upstream_root: Optional[str]
) -> Tuple[str, int, int]:
    """Verify exact verbatim line quotes on every finding; tag mismatches as UNVERIFIED."""
    cache: Dict[str, Optional[List[str]]] = {}
    out_lines: List[str] = []
    total_findings = 0
    unverified_findings = 0

    for line in text.splitlines():
        m = FINDING_LINE_RE.match(line)
        if not m:
            out_lines.append(line)
            continue

        total_findings += 1
        relpath = m.group(3)
        start_ln = int(m.group(4))
        end_ln = int(m.group(5)) if m.group(5) else start_ln
        rest = m.group(6)

        qm = QUOTE_RE.search(rest)
        if not qm:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: missing verbatim quote]")
            continue

        quote = (qm.group(1) or qm.group(2) or qm.group(3) or qm.group(4) or "").strip()
        if not quote:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: empty quote]")
            continue

        flines = load_file_lines(repo, head_rev, upstream_root, relpath, cache)
        if flines is None:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: file not found ({relpath})]")
            continue
        if start_ln < 1 or start_ln > len(flines):
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: line {start_ln} out of range 1..{len(flines)}]")
            continue

        hi_ln = min(len(flines), max(start_ln, end_ln))
        slice_lines = flines[start_ln - 1 : hi_ln]
        if any(quote in src_ln for src_ln in slice_lines):
            out_lines.append(line)
        else:
            other_ln = next((i + 1 for i, src_ln in enumerate(flines) if quote in src_ln), None)
            unverified_findings += 1
            if other_ln is not None:
                out_lines.append(
                    f"{line} [UNVERIFIED: quote not at line {start_ln} (found at line {other_ln})]"
                )
            else:
                out_lines.append(f"{line} [UNVERIFIED: quote does not match {relpath}:{start_ln}]")

    return ("\n".join(out_lines), total_findings, unverified_findings)


def cmd_verify(args: argparse.Namespace) -> int:
    meta = json.loads(Path(args.meta_json).read_text(encoding="utf-8"))
    audit_text = Path(args.raw_out).read_text(encoding="utf-8", errors="replace").strip()

    verified_text, total_findings, unverified_findings = verify_finding_quotes(
        audit_text,
        repo=args.repo,
        head_rev=meta.get("head_rev"),
        upstream_root=meta.get("upstream_root"),
    )

    status, reason = parse_verdict(verified_text)
    unreviewed: List[str] = list(meta.get("unreviewed_ranges") or [])

    if status == "PASS" and unreviewed:
        status = "INCOMPLETE"
        reason = (
            "diff was cut; PASS is blocked until unreviewed ranges are supplied via --extra-context: "
            + ", ".join(unreviewed)
        )

    exit_code = 0 if status == "PASS" else (1 if status == "FAIL" else 2)
    quote_summary = (
        f"{total_findings - unverified_findings}/{total_findings} verified"
        + (f" ({unverified_findings} UNVERIFIED)" if unverified_findings else "")
    )

    if unreviewed:
        print("Unreviewed cut diff parts:")
        for rng in unreviewed:
            print(f"  - {rng}")
    print(f"Quote check: {quote_summary}")
    print(f"Result:      {status} ({reason})")

    report_lines = [
        "# PR Audit Report",
        "",
        f"- **Target:** {args.target}",
        f"- **Ticket:** {args.ticket}",
        f"- **Input size:** {args.input_summary}",
        f"- **Result:** {status} ({reason})",
        f"- **Quote check:** {quote_summary}",
        "",
        "## Findings",
        "",
    ]
    if unreviewed:
        report_lines.append("Unreviewed cut diff parts: " + ", ".join(f"`{r}`" for r in unreviewed))
        report_lines.append("")
    report_lines.append(verified_text.strip() or "(empty reply)")
    report_lines.append("")

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(report_lines), encoding="utf-8")

    print(f"Report:      {out_path}")
    print("---")
    if verified_text.strip():
        print(verified_text)
    else:
        print("INCOMPLETE: empty reply")
    if status == "INCOMPLETE":
        print(f"INCOMPLETE: {reason}")
    return exit_code


def main() -> int:
    ap = argparse.ArgumentParser(description="Runner and verifier for tools/dev/pr-audit.sh")
    sub = ap.add_subparsers(dest="subcmd", required=True)

    p_run = sub.add_parser("run", help="Run review command with process-group timeout")
    p_run.add_argument("--timeout", type=float, required=True)
    p_run.add_argument("--stdin-file", required=True)
    p_run.add_argument("--stdout-file", required=True)
    p_run.add_argument("--stderr-file", required=True)
    p_run.add_argument("--cwd", default="")
    p_run.add_argument("cmd", nargs=argparse.REMAINDER)

    p_ver = sub.add_parser("verify", help="Verify verdict, cut-diff completeness, and quotes")
    p_ver.add_argument("--repo", required=True)
    p_ver.add_argument("--meta-json", required=True)
    p_ver.add_argument("--raw-out", required=True)
    p_ver.add_argument("--target", required=True)
    p_ver.add_argument("--ticket", required=True)
    p_ver.add_argument("--input-summary", required=True)
    p_ver.add_argument("--out", required=True)

    args = ap.parse_args()
    if args.subcmd == "run":
        return cmd_run(args)
    return cmd_verify(args)


if __name__ == "__main__":
    sys.exit(main())
