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
from datetime import datetime, timezone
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
    """Execute auditor CLI with strict process-group timeout enforcement."""
    cmd = args.cmd
    if cmd and cmd[0] == "--":
        cmd = cmd[1:]
    if not cmd:
        sys.stderr.write("INCOMPLETE: no command given to pr_audit_verify.py run\n")
        return 2

    if args.prompt_flag:
        prompt_text = Path(args.stdin_file).read_text(encoding="utf-8", errors="replace")
        cmd = list(cmd) + [args.prompt_flag, prompt_text]

    with open(args.stdin_file, "rb") as fin, open(args.stdout_file, "wb") as fout, open(
        args.stderr_file, "wb"
    ) as ferr:
        proc = subprocess.Popen(
            cmd,
            stdin=subprocess.DEVNULL if args.prompt_flag else fin,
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
                f"INCOMPLETE: auditor CLI timed out after {args.timeout}s and was stopped.\n"
            )
            return 2

    if rc != 0:
        err_text = Path(args.stderr_file).read_text(encoding="utf-8", errors="replace").strip()
        sys.stderr.write(f"INCOMPLETE: auditor CLI exited {rc}\n")
        if err_text:
            for ln in err_text.splitlines()[:20]:
                sys.stderr.write(f"  {ln}\n")
        return 2
    return 0


def extract_cli_payload(auditor: str, raw_path: Path, fallback_model: str) -> Tuple[str, str]:
    raw = raw_path.read_text(encoding="utf-8", errors="replace").strip()
    if not raw:
        return (fallback_model or f"{auditor}-default", "")
    if auditor in ("claude", "agy"):
        try:
            data = json.loads(raw)
        except json.JSONDecodeError:
            # Handle trailing/leading log lines around a JSON object if present
            data = None
            for line in reversed(raw.splitlines()):
                line = line.strip()
                if line.startswith("{") and line.endswith("}"):
                    try:
                        data = json.loads(line)
                        break
                    except json.JSONDecodeError:
                        continue
            if data is None:
                return (fallback_model or f"{auditor}-default", raw)
        if auditor == "claude":
            mu = data.get("modelUsage") or {}
            if isinstance(mu, dict) and mu:
                model = ", ".join(sorted(mu.keys()))
            else:
                model = data.get("model") or fallback_model or "claude-default"
            text = data.get("result")
            if text is None:
                text = ""
            return (str(model), str(text))
        # agy JSON schema: supports {model/modelName, result/response/text/output}
        model = (
            data.get("model")
            or data.get("modelName")
            or (data.get("meta") or {}).get("model")
            or fallback_model
            or "agy-default"
        )
        text = (
            data.get("result")
            or data.get("response")
            or data.get("text")
            or data.get("output")
            or ""
        )
        return (str(model), str(text))
    return (fallback_model or f"{auditor}-default", raw)


def parse_verdict(text: str) -> Tuple[str, str]:
    """Return (status, reason) where status is PASS, FAIL, or INCOMPLETE."""
    if not text or not text.strip():
        return ("INCOMPLETE", "empty reply from auditor")

    found: List[str] = []
    for raw_line in text.splitlines():
        m = VERDICT_LINE_RE.match(raw_line.strip())
        if m:
            v = m.group(1).upper()
            if v not in found:
                found.append(v)

    if not found:
        return ("INCOMPLETE", "missing explicit VERDICT line (possible refusal or malformed reply)")
    if len(found) > 1:
        return ("INCOMPLETE", f"conflicting verdicts in reply: {', '.join(found)}")
    v = found[0]
    if v == "NEED_MORE_CONTEXT":
        return ("INCOMPLETE", "auditor returned VERDICT: NEED_MORE_CONTEXT")
    if v == "FAIL":
        return ("FAIL", "explicit VERDICT: FAIL")
    if v == "PASS":
        return ("PASS", "explicit VERDICT: PASS")
    return ("INCOMPLETE", f"unrecognized verdict: {v}")


def read_target_lines(
    repo: str, head_rev: Optional[str], upstream_root: Optional[str], path: str
) -> Optional[List[str]]:
    if path.startswith("upstream-src/") and upstream_root:
        rel = path[len("upstream-src/") :]
        p = Path(upstream_root) / rel
        if p.is_file():
            return p.read_text(encoding="utf-8", errors="replace").splitlines()
        return None
    if head_rev is None:
        p = Path(repo) / path
        if p.is_file():
            return p.read_text(encoding="utf-8", errors="replace").splitlines()
        return None
    res = subprocess.run(
        ["git", "-C", repo, "show", f"{head_rev}:{path}"],
        capture_output=True,
        text=True,
        errors="replace",
    )
    if res.returncode != 0:
        return None
    return res.stdout.splitlines()


def verify_finding_quotes(
    audit_text: str, repo: str, head_rev: Optional[str], upstream_root: Optional[str]
) -> Tuple[str, int, int]:
    """Verify exact verbatim quotes on every finding line. Mark mismatches as UNVERIFIED."""
    file_cache: Dict[str, Optional[List[str]]] = {}
    out_lines: List[str] = []
    total_findings = 0
    unverified_findings = 0

    for line in audit_text.splitlines():
        fm = FINDING_LINE_RE.match(line)
        if not fm:
            out_lines.append(line)
            continue
        total_findings += 1
        relpath = fm.group(3)
        start_ln = int(fm.group(4))
        end_ln = int(fm.group(5)) if fm.group(5) else start_ln
        rest = fm.group(6)

        qm = QUOTE_RE.search(rest)
        if not qm:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: missing quote]")
            continue

        quote = (qm.group(1) or qm.group(2) or qm.group(3) or qm.group(4) or "").strip()
        if not quote:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: empty quote]")
            continue

        if relpath not in file_cache:
            file_cache[relpath] = read_target_lines(repo, head_rev, upstream_root, relpath)
        flines = file_cache[relpath]
        if flines is None:
            unverified_findings += 1
            out_lines.append(f"{line} [UNVERIFIED: file not found at target rev]")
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
            # Check if quote exists elsewhere in the file for a clearer diagnostic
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
    model_id, audit_text = extract_cli_payload(args.auditor, Path(args.raw_out), args.model or "")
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

    print(f"Auditor model: {model_id} ({args.cli_version})")
    if unreviewed:
        print("Unreviewed cut diff parts:")
        for rng in unreviewed:
            print(f"  - {rng}")
    if total_findings > 0:
        print(
            f"Quote check:  {total_findings - unverified_findings}/{total_findings} findings verified"
            + (f" ({unverified_findings} UNVERIFIED)" if unverified_findings else "")
        )
    print(f"Audit status: {status} ({reason})")

    ts = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    report_lines = [
        "# PR Audit Report",
        "",
        f"- **Target:** {args.target}",
        f"- **Author model:** {args.author}",
        f"- **Auditor CLI:** {args.auditor} ({args.cli_version})",
        f"- **Auditor model:** {model_id}",
        f"- **Input size:** {args.input_summary}",
        f"- **Audit status:** {status} ({reason})",
        f"- **Quote verification:** {total_findings - unverified_findings}/{total_findings} verified ({unverified_findings} UNVERIFIED)",
        f"- **Timestamp:** {ts}",
    ]
    if unreviewed:
        report_lines.append("- **Unreviewed cut diff parts:** " + ", ".join(f"`{r}`" for r in unreviewed))
    report_lines.extend(["", "---", "", verified_text.strip() or "(empty reply)", ""])

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(report_lines), encoding="utf-8")

    print(f"Report saved: {out_path}")
    print("---")
    if verified_text.strip():
        print(verified_text)
    else:
        print("INCOMPLETE: empty reply")
    if status == "INCOMPLETE":
        print(f"INCOMPLETE: {reason}")
    return exit_code


def main() -> int:
    ap = argparse.ArgumentParser(description="Runner & verifier for tools/dev/pr-audit.sh")
    sub = ap.add_subparsers(dest="subcmd", required=True)

    p_run = sub.add_parser("run", help="Run auditor CLI with process-group timeout")
    p_run.add_argument("--timeout", type=float, required=True)
    p_run.add_argument("--stdin-file", required=True)
    p_run.add_argument("--stdout-file", required=True)
    p_run.add_argument("--stderr-file", required=True)
    p_run.add_argument("--cwd", default="")
    p_run.add_argument("--prompt-flag", default="", help="Pass stdin_file text as <flag> <text> argv instead of stdin")
    p_run.add_argument("cmd", nargs=argparse.REMAINDER)

    p_ver = sub.add_parser("verify", help="Verify verdict, cut diff guard, and quotes")
    p_ver.add_argument("--repo", required=True)
    p_ver.add_argument("--meta-json", required=True)
    p_ver.add_argument("--raw-out", required=True)
    p_ver.add_argument("--auditor", required=True)
    p_ver.add_argument("--author", required=True)
    p_ver.add_argument("--cli-version", required=True)
    p_ver.add_argument("--model", default="")
    p_ver.add_argument("--target", required=True)
    p_ver.add_argument("--input-summary", required=True)
    p_ver.add_argument("--out", required=True)

    args = ap.parse_args()
    if args.subcmd == "run":
        return cmd_run(args)
    return cmd_verify(args)


if __name__ == "__main__":
    sys.exit(main())
