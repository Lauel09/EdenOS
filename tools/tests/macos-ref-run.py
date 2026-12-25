#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Run opt-in command-line probes on a macOS runner via tools/tests/diff-oracle.sh.

Opt-in contract (first 40 lines of a .c/.m/.mm/.cpp/.cc/.cxx probe under tools/tests/):
    /* EDEN-MACOS-REF: -framework Foundation */
    // EDEN-MACOS-REF:

Every other file changed under tools/tests/ is explicitly reported as "not run"
with a concrete reason. Compiles against the runner's own SDK via
tools/tests/diff-oracle.sh run-host, enforces a per-probe timeout, fails on
compile error, crash, timeout, or 0 CHECK lines, writes a `Check | macOS` table
to GITHUB_STEP_SUMMARY, and saves raw outputs to OUT_DIR.
"""

import os
import re
import shlex
import signal
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
TESTS_DIR = REPO_ROOT / "tools" / "tests"
DIFF_ORACLE = TESTS_DIR / "diff-oracle.sh"

COMPILED_EXTS = {".c", ".m", ".mm", ".cpp", ".cc", ".cxx"}
SCRIPT_EXTS = {".sh", ".py", ".swift"}
MARKER_RE = re.compile(r"^\s*(?:/\*+|//|\*)\s*EDEN-MACOS-REF:(.*?)(?:\*/)?\s*$")
CHECK_RE = re.compile(r"^CHECK\s+([^:\s]+):\s*(.*)$")


def md_escape(value: str) -> str:
    return value.replace("\\", "\\\\").replace("|", "\\|").replace("\r", "").replace("\n", " ")


def run_capture(cmd: List[str]) -> str:
    p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", check=False)
    return (p.stdout or p.stderr).strip()


def collect_macos_info() -> Dict[str, str]:
    info: Dict[str, str] = {}
    info["product_name"] = run_capture(["sw_vers", "-productName"]) or "unknown"
    info["product_version"] = run_capture(["sw_vers", "-productVersion"]) or "unknown"
    info["build_version"] = run_capture(["sw_vers", "-buildVersion"]) or "unknown"
    info["arch"] = run_capture(["uname", "-m"]) or "unknown"
    info["sdk_version"] = run_capture(["xcrun", "--show-sdk-version"]) or "unknown"
    info["sdk_path"] = run_capture(["xcrun", "--show-sdk-path"]) or "unknown"
    clang_ver = run_capture(["clang", "--version"])
    info["clang"] = clang_ver.splitlines()[0] if clang_ver else "unknown"
    return info


def read_opt_in_marker(path: Path) -> Tuple[bool, Optional[List[str]], Optional[str]]:
    """Return (found, flags, parse_error) by inspecting the first 40 lines."""
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()[:40]
    except OSError as exc:
        return False, None, f"unreadable file: {exc}"
    for line in lines:
        m = MARKER_RE.match(line)
        if m:
            raw_flags = m.group(1).strip()
            try:
                flags = shlex.split(raw_flags) if raw_flags else []
            except ValueError as exc:
                return True, None, f"invalid EDEN-MACOS-REF flags: {exc}"
            return True, flags, None
    return False, None, None


def sanitize_filename(rel_path: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "__", rel_path.lstrip("/"))


def parse_checks(text: str) -> List[Tuple[str, str]]:
    checks: Dict[str, str] = {}
    order: List[str] = []
    for raw in text.splitlines():
        m = CHECK_RE.match(raw.strip())
        if m:
            key, val = m.group(1), m.group(2).strip()
            if key not in checks:
                order.append(key)
            checks[key] = val
    return [(k, checks[k]) for k in order]


def discover_pr_files(base_sha: str, head_sha: str) -> List[Tuple[str, str]]:
    """Return list of (status, repo_relative_path) for changed files under tools/tests/."""
    if not base_sha or not head_sha:
        raise RuntimeError("PR_BASE_SHA and PR_HEAD_SHA must be set for pull_request runs")
    cmd = [
        "git",
        "-C",
        str(REPO_ROOT),
        "diff",
        "--name-status",
        "-z",
        f"{base_sha}...{head_sha}",
        "--",
        "tools/tests/",
    ]
    p = subprocess.run(cmd, capture_output=True, check=False)
    if p.returncode != 0:
        err = p.stderr.decode("utf-8", "replace").strip()
        raise RuntimeError(f"git diff failed: {err}")

    tokens = [t.decode("utf-8", "surrogateescape") for t in p.stdout.split(b"\0") if t]
    results: List[Tuple[str, str]] = []
    i = 0
    while i < len(tokens):
        status = tokens[i]
        i += 1
        code = status[0]
        if code in ("R", "C"):
            if i + 1 >= len(tokens):
                break
            _old_path, new_path = tokens[i], tokens[i + 1]
            i += 2
            results.append((code, new_path))
        else:
            if i >= len(tokens):
                break
            path = tokens[i]
            i += 1
            results.append((code, path))
    return results


def resolve_dispatch_probe(query: str) -> Path:
    """Resolve a workflow_dispatch probe name or path strictly within tools/tests/."""
    q = query.strip()
    if not q:
        raise ValueError("empty probe input")

    tests_root = TESTS_DIR.resolve()
    candidates = []
    for base in (REPO_ROOT, TESTS_DIR):
        cand = (base / q).resolve()
        try:
            cand.relative_to(tests_root)
        except ValueError:
            continue
        if cand.is_file():
            candidates.append(cand)

    if candidates:
        return candidates[0]

    # Basename / stem search inside tools/tests/
    matches = []
    for path in sorted(tests_root.rglob("*")):
        if not path.is_file():
            continue
        if path.name == q or path.stem == q:
            matches.append(path)

    if len(matches) == 1:
        return matches[0]
    if len(matches) > 1:
        rels = ", ".join(str(m.relative_to(REPO_ROOT)) for m in matches[:8])
        raise ValueError(f"ambiguous probe name '{q}'; matches: {rels}")
    raise ValueError(f"probe not found under tools/tests/: '{q}'")


def run_probe(
    rel_path: str,
    flags: List[str],
    timeout_s: int,
    out_dir: Path,
) -> Dict[str, object]:
    """Compile and run one probe via tools/tests/diff-oracle.sh run-host with a timeout."""
    slug = sanitize_filename(rel_path)
    raw_out = out_dir / f"{slug}.macos.txt"
    diag_out = out_dir / f"{slug}.diag.txt"
    if raw_out.exists():
        raw_out.unlink()

    cmd = ["sh", str(DIFF_ORACLE), "run-host", rel_path, str(raw_out), "--", *flags]
    proc = subprocess.Popen(
        cmd,
        cwd=str(REPO_ROOT),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        errors="replace",
        start_new_session=True,
    )
    timed_out = False
    try:
        diag_text, _ = proc.communicate(timeout=timeout_s)
    except subprocess.TimeoutExpired:
        timed_out = True
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        try:
            diag_text, _ = proc.communicate(timeout=2)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            diag_text, _ = proc.communicate()

    diag_out.write_text(diag_text or "", encoding="utf-8")
    raw_text = raw_out.read_text(encoding="utf-8", errors="replace") if raw_out.exists() else ""
    checks = parse_checks(raw_text)

    if timed_out:
        status = f"TIMEOUT (> {timeout_s}s)"
        passed = False
    elif proc.returncode != 0:
        if not raw_out.exists():
            status = f"COMPILE FAILED (exit {proc.returncode})"
        elif proc.returncode > 128:
            sig = proc.returncode - 128
            status = f"CRASHED (signal {sig}, exit {proc.returncode})"
        else:
            status = f"NON-ZERO EXIT (exit {proc.returncode})"
        passed = False
    elif not checks:
        status = "NO PER-CHECK OUTPUT (0 CHECK lines)"
        passed = False
    else:
        status = f"PASS ({len(checks)} check(s))"
        passed = True

    return {
        "path": rel_path,
        "flags": flags,
        "status": status,
        "passed": passed,
        "checks": checks,
        "diag": diag_text or "",
        "raw_file": raw_out.name if raw_out.exists() else "",
    }


def classify_not_run(status_code: str, rel_path: str) -> str:
    if status_code == "D":
        return "file deleted in PR"
    ext = Path(rel_path).suffix.lower()
    if ext in COMPILED_EXTS:
        return "missing EDEN-MACOS-REF: marker"
    if ext in SCRIPT_EXTS:
        return "not a compiled C/ObjC/C++ probe (only C/ObjC/C++ probes with EDEN-MACOS-REF: run here)"
    return "non-probe file"


def build_summary(
    env_info: Dict[str, str],
    timeout_s: int,
    run_results: List[Dict[str, object]],
    not_run: List[Tuple[str, str]],
) -> str:
    lines = [
        "## macOS Reference Probes",
        "",
        f"- **macOS:** {env_info['product_name']} {env_info['product_version']} (Build `{env_info['build_version']}`, `{env_info['arch']}`)",
        f"- **SDK:** {env_info['sdk_version']} (`{env_info['sdk_path']}`)",
        f"- **Compiler:** `{env_info['clang']}`",
        f"- **Per-probe timeout:** {timeout_s}s",
        "",
    ]

    if not run_results:
        lines.append("No opt-in `EDEN-MACOS-REF:` probes were changed in this run.")
        lines.append("")

    for res in run_results:
        path = str(res["path"])
        status = str(res["status"])
        checks: List[Tuple[str, str]] = res["checks"]  # type: ignore[assignment]
        lines.append(f"### `{path}` — {status}")
        lines.append("")
        if checks:
            lines.append("| Check | macOS |")
            lines.append("|---|---|")
            for k, v in checks:
                lines.append(f"| {md_escape(k)} | {md_escape(v)} |")
            lines.append("")
        if not res["passed"]:
            diag = str(res["diag"]).strip()
            if diag:
                tail = "\n".join(diag.splitlines()[-40:])
                lines.append("```text")
                lines.append(tail)
                lines.append("```")
                lines.append("")

    if not_run:
        lines.append("### Not run")
        lines.append("")
        lines.append("| File | Reason |")
        lines.append("|---|---|")
        for rel_path, reason in not_run:
            lines.append(f"| `{md_escape(rel_path)}` | {md_escape(reason)} |")
        lines.append("")

    return "\n".join(lines)


def main() -> int:
    event = os.environ.get("GITHUB_EVENT_NAME", "local")
    timeout_s = int(os.environ.get("PROBE_TIMEOUT_S", "30"))
    out_dir = Path(os.environ.get("OUT_DIR", "/tmp/macos-reference-out"))
    out_dir.mkdir(parents=True, exist_ok=True)

    env_info = collect_macos_info()
    env_text = (
        f"ProductName: {env_info['product_name']}\n"
        f"ProductVersion: {env_info['product_version']}\n"
        f"BuildVersion: {env_info['build_version']}\n"
        f"Arch: {env_info['arch']}\n"
        f"SDKVersion: {env_info['sdk_version']}\n"
        f"SDKPath: {env_info['sdk_path']}\n"
        f"Clang: {env_info['clang']}\n"
    )
    (out_dir / "env.txt").write_text(env_text, encoding="utf-8")
    print("=== macOS Runner Environment ===")
    print(env_text.rstrip())

    candidates: List[Tuple[str, str]] = []
    dispatch_mode = False
    if event == "workflow_dispatch" or os.environ.get("DISPATCH_PROBE", "").strip():
        dispatch_mode = True
        query = os.environ.get("DISPATCH_PROBE", "")
        try:
            resolved = resolve_dispatch_probe(query)
        except ValueError as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            summary = build_summary(env_info, timeout_s, [], [(query or "(empty)", str(exc))])
            (out_dir / "summary.md").write_text(summary, encoding="utf-8")
            summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
            if summary_path:
                with open(summary_path, "a", encoding="utf-8") as fh:
                    fh.write(summary)
            return 1
        candidates.append(("M", str(resolved.relative_to(REPO_ROOT))))
    elif event == "pull_request":
        base_sha = os.environ.get("PR_BASE_SHA", "")
        head_sha = os.environ.get("PR_HEAD_SHA", "")
        candidates = discover_pr_files(base_sha, head_sha)
    else:
        print(
            "Usage: set DISPATCH_PROBE=<probe> or GITHUB_EVENT_NAME=pull_request with PR_BASE_SHA/PR_HEAD_SHA",
            file=sys.stderr,
        )
        return 2

    run_results: List[Dict[str, object]] = []
    not_run: List[Tuple[str, str]] = []
    failed = False

    for status_code, rel_path in candidates:
        full_path = REPO_ROOT / rel_path
        if status_code == "D" or not full_path.is_file():
            reason = classify_not_run("D", rel_path)
            print(f"NOT RUN: {rel_path} ({reason})")
            not_run.append((rel_path, reason))
            continue

        ext = full_path.suffix.lower()
        if ext not in COMPILED_EXTS:
            reason = classify_not_run(status_code, rel_path)
            print(f"NOT RUN: {rel_path} ({reason})")
            not_run.append((rel_path, reason))
            if dispatch_mode:
                failed = True
            continue

        found, flags, parse_err = read_opt_in_marker(full_path)
        if not found:
            reason = parse_err or classify_not_run(status_code, rel_path)
            print(f"NOT RUN: {rel_path} ({reason})")
            not_run.append((rel_path, reason))
            if dispatch_mode:
                failed = True
            continue

        if parse_err or flags is None:
            print(f"FAIL: {rel_path} ({parse_err})", file=sys.stderr)
            run_results.append(
                {
                    "path": rel_path,
                    "flags": [],
                    "status": f"INVALID MARKER ({parse_err})",
                    "passed": False,
                    "checks": [],
                    "diag": parse_err or "",
                    "raw_file": "",
                }
            )
            failed = True
            continue

        print(f"RUN: {rel_path} (flags={flags}, timeout={timeout_s}s)")
        res = run_probe(rel_path, flags, timeout_s, out_dir)
        print(f"RESULT: {rel_path} -> {res['status']}")
        if not res["passed"]:
            failed = True
            diag = str(res["diag"]).strip()
            if diag:
                print(diag, file=sys.stderr)
        run_results.append(res)

    summary = build_summary(env_info, timeout_s, run_results, not_run)
    (out_dir / "summary.md").write_text(summary, encoding="utf-8")
    summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8") as fh:
            fh.write(summary)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
