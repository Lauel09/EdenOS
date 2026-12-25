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
with a concrete reason. Compiles each opted-in probe for both arm64 and x86_64
against the runner's own SDK via tools/tests/diff-oracle.sh run-host, enforces a
per-probe timeout, fails on compile error, crash, timeout, 0 CHECK lines,
duplicate CHECK names, or any CHECK value equal to or starting with "FAIL"
(even if the probe exits 0), writes a `Check | macOS arm64 | macOS x86_64`
table to GITHUB_STEP_SUMMARY, and saves separate raw files per architecture in
OUT_DIR.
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
TARGET_ARCHES = ("arm64", "x86_64")
MARKER_RE = re.compile(r"^\s*(?:/\*+|//|\*)\s*EDEN-MACOS-REF:(.*?)(?:\*/)?\s*$")
CHECK_RE = re.compile(r"^CHECK\s+([^:\s]+):\s*(.*)$")


def is_fail_value(val: str) -> bool:
    """Return True when a CHECK value is FAIL or starts with 'FAIL'."""
    return val == "FAIL" or val.startswith("FAIL")


def md_escape(value: str) -> str:
    return value.replace("\\", "\\\\").replace("|", "\\|").replace("\r", "").replace("\n", " ")


def run_capture(cmd: List[str]) -> str:
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", check=False)
    except OSError:
        return ""
    return (p.stdout or p.stderr).strip()


def detect_x86_64_support(host_arch: str) -> Tuple[bool, str]:
    """Return (can_run_x86_64, detail) on this macOS host."""
    if host_arch == "x86_64":
        return True, "native x86_64"
    try:
        p = subprocess.run(
            ["arch", "-x86_64", "/usr/bin/true"],
            capture_output=True,
            text=True,
            errors="replace",
            check=False,
        )
    except OSError as exc:
        return False, f"Rosetta unavailable ({exc})"
    if p.returncode == 0:
        return True, "Rosetta 2 on arm64"
    err_lines = (p.stderr or p.stdout or "").strip().splitlines()
    detail = err_lines[0] if err_lines else f"exit {p.returncode}"
    return False, f"Rosetta unavailable ({detail})"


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
    x86_ok, x86_detail = detect_x86_64_support(info["arch"])
    info["x86_64_supported"] = "yes" if x86_ok else "no"
    info["x86_64_detail"] = x86_detail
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


def parse_checks(text: str) -> Tuple[List[Tuple[str, str]], List[str]]:
    """Parse CHECK lines keeping first-seen entries and collecting repeated check names."""
    checks: Dict[str, str] = {}
    order: List[str] = []
    duplicates: List[str] = []
    dup_seen = set()
    for raw in text.splitlines():
        m = CHECK_RE.match(raw.strip())
        if m:
            key, val = m.group(1), m.group(2).strip()
            if key in checks:
                if key not in dup_seen:
                    dup_seen.add(key)
                    duplicates.append(key)
            else:
                order.append(key)
                checks[key] = val
    return [(k, checks[k]) for k in order], duplicates


def evaluate_probe_output(
    raw_text: str,
    raw_exists: bool,
    returncode: int,
    timed_out: bool,
    timeout_s: int,
) -> Dict[str, object]:
    """Evaluate a single-architecture probe run and classify pass/fail status."""
    checks, duplicates = parse_checks(raw_text)
    failed_checks = [k for k, v in checks if is_fail_value(v)]

    if timed_out:
        status = f"TIMEOUT (> {timeout_s}s)"
        passed = False
    elif returncode != 0:
        if not raw_exists:
            status = f"COMPILE FAILED (exit {returncode})"
        elif returncode > 128:
            sig = returncode - 128
            status = f"CRASHED (signal {sig}, exit {returncode})"
        else:
            status = f"NON-ZERO EXIT (exit {returncode})"
        passed = False
    elif not checks:
        status = "NO PER-CHECK OUTPUT (0 CHECK lines)"
        passed = False
    elif duplicates or failed_checks:
        problems: List[str] = []
        if duplicates:
            problems.append(f"DUPLICATE CHECK ({', '.join(duplicates)})")
        if failed_checks:
            problems.append(f"MACOS FAILED ({', '.join(failed_checks)})")
        status = "; ".join(problems)
        passed = False
    else:
        status = f"PASS ({len(checks)} check(s))"
        passed = True

    return {
        "status": status,
        "passed": passed,
        "checks": checks,
        "duplicates": duplicates,
        "failed_checks": failed_checks,
    }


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


def run_probe_arch(
    rel_path: str,
    flags: List[str],
    arch: str,
    timeout_s: int,
    out_dir: Path,
) -> Dict[str, object]:
    """Compile and run one probe for a specific macOS architecture with a timeout."""
    slug = sanitize_filename(rel_path)
    raw_out = out_dir / f"{slug}.macos-{arch}.txt"
    diag_out = out_dir / f"{slug}.{arch}.diag.txt"
    if raw_out.exists():
        raw_out.unlink()

    cmd = ["sh", str(DIFF_ORACLE), "run-host", rel_path, str(raw_out), "--", "-arch", arch, *flags]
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
    raw_exists = raw_out.exists()
    raw_text = raw_out.read_text(encoding="utf-8", errors="replace") if raw_exists else ""
    eval_res = evaluate_probe_output(
        raw_text=raw_text,
        raw_exists=raw_exists,
        returncode=proc.returncode,
        timed_out=timed_out,
        timeout_s=timeout_s,
    )

    return {
        "arch": arch,
        "ran": True,
        "status": eval_res["status"],
        "passed": eval_res["passed"],
        "checks": eval_res["checks"],
        "duplicates": eval_res["duplicates"],
        "failed_checks": eval_res["failed_checks"],
        "diag": diag_text or "",
        "raw_file": raw_out.name if raw_exists else "",
    }


def make_not_run_arch(arch: str, reason: str) -> Dict[str, object]:
    return {
        "arch": arch,
        "ran": False,
        "status": f"not run ({reason})",
        "passed": True,
        "checks": [],
        "duplicates": [],
        "failed_checks": [],
        "diag": "",
        "raw_file": "",
    }


def run_probe(
    rel_path: str,
    flags: List[str],
    timeout_s: int,
    out_dir: Path,
    x86_64_supported: bool,
    x86_64_detail: str,
) -> Dict[str, object]:
    """Run an opted-in probe for both arm64 and x86_64."""
    arch_results: Dict[str, Dict[str, object]] = {}

    print(f"RUN [arm64]: {rel_path} (flags={flags}, timeout={timeout_s}s)")
    arm_res = run_probe_arch(rel_path, flags, "arm64", timeout_s, out_dir)
    print(f"RESULT [arm64]: {rel_path} -> {arm_res['status']}")
    arch_results["arm64"] = arm_res

    if x86_64_supported:
        print(f"RUN [x86_64]: {rel_path} (flags={flags}, timeout={timeout_s}s, via {x86_64_detail})")
        x86_res = run_probe_arch(rel_path, flags, "x86_64", timeout_s, out_dir)
        print(f"RESULT [x86_64]: {rel_path} -> {x86_res['status']}")
    else:
        x86_res = make_not_run_arch("x86_64", x86_64_detail)
        print(f"RESULT [x86_64]: {rel_path} -> {x86_res['status']}")
    arch_results["x86_64"] = x86_res

    passed = bool(arm_res["passed"]) and bool(x86_res["passed"])
    return {
        "path": rel_path,
        "flags": flags,
        "passed": passed,
        "arches": arch_results,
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


def format_check_cell(
    arch_res: Dict[str, object],
    checks_map: Dict[str, str],
    key: str,
) -> str:
    if not arch_res.get("ran", True):
        return str(arch_res["status"])
    if key not in checks_map:
        return "missing"
    val = checks_map[key]
    if is_fail_value(val):
        return "MACOS FAILED" if val == "FAIL" else f"MACOS FAILED ({val})"
    return val


def build_summary(
    env_info: Dict[str, str],
    timeout_s: int,
    run_results: List[Dict[str, object]],
    not_run: List[Tuple[str, str]],
) -> str:
    lines = [
        "## macOS Reference Probes",
        "",
        f"- **macOS:** {env_info['product_name']} {env_info['product_version']} (Build `{env_info['build_version']}`, host `{env_info['arch']}`)",
        f"- **x86_64 execution:** {env_info['x86_64_detail']}",
        f"- **SDK:** {env_info['sdk_version']} (`{env_info['sdk_path']}`)",
        f"- **Compiler:** `{env_info['clang']}`",
        f"- **Per-probe timeout:** {timeout_s}s per architecture",
        "- **Architecture parity note:** always compare the same architecture on both sides (`arm64` with `arm64`, `x86_64`/`amd64` with `amd64`).",
        "",
    ]

    if not run_results:
        lines.append("No opt-in `EDEN-MACOS-REF:` probes were changed in this run.")
        lines.append("")

    for res in run_results:
        path = str(res["path"])
        arches: Dict[str, Dict[str, object]] = res["arches"]  # type: ignore[assignment]
        arm_res = arches["arm64"]
        x86_res = arches["x86_64"]
        lines.append(
            f"### `{path}` — arm64: {arm_res['status']} | x86_64: {x86_res['status']}"
        )
        lines.append("")

        raw_files = [
            f"`{arches[a]['raw_file']}`" for a in TARGET_ARCHES if arches[a].get("raw_file")
        ]
        if raw_files:
            lines.append(f"Raw outputs: {', '.join(raw_files)}")
            lines.append("")

        arm_checks: List[Tuple[str, str]] = arm_res["checks"]  # type: ignore[assignment]
        x86_checks: List[Tuple[str, str]] = x86_res["checks"]  # type: ignore[assignment]
        arm_map = dict(arm_checks)
        x86_map = dict(x86_checks)

        all_keys: List[str] = []
        seen = set()
        for seq in (arm_checks, x86_checks):
            for k, _ in seq:
                if k not in seen:
                    seen.add(k)
                    all_keys.append(k)

        if all_keys:
            lines.append("| Check | macOS arm64 | macOS x86_64 |")
            lines.append("|---|---|---|")
            for k in all_keys:
                c_arm = format_check_cell(arm_res, arm_map, k)
                c_x86 = format_check_cell(x86_res, x86_map, k)
                lines.append(f"| {md_escape(k)} | {md_escape(c_arm)} | {md_escape(c_x86)} |")
            lines.append("")

        for arch in TARGET_ARCHES:
            ares = arches[arch]
            if not ares["passed"]:
                dups: List[str] = ares.get("duplicates", [])  # type: ignore[assignment]
                fails: List[str] = ares.get("failed_checks", [])  # type: ignore[assignment]
                if dups:
                    lines.append(
                        f"- **{arch} duplicate CHECK name(s):** {', '.join(f'`{md_escape(d)}`' for d in dups)}"
                    )
                if fails:
                    lines.append(
                        f"- **{arch} MACOS FAILED check(s):** {', '.join(f'`{md_escape(f)}`' for f in fails)}"
                    )
                diag = str(ares.get("diag", "")).strip()
                if diag:
                    tail = "\n".join(diag.splitlines()[-40:])
                    lines.append(f"#### `{arch}` diagnostics")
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
        f"X86_64Support: {env_info['x86_64_supported']} ({env_info['x86_64_detail']})\n"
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

    x86_supported = env_info["x86_64_supported"] == "yes"
    x86_detail = env_info["x86_64_detail"]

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
            err_arch = {
                "ran": True,
                "status": f"INVALID MARKER ({parse_err})",
                "passed": False,
                "checks": [],
                "duplicates": [],
                "failed_checks": [],
                "diag": parse_err or "",
                "raw_file": "",
            }
            run_results.append(
                {
                    "path": rel_path,
                    "flags": [],
                    "passed": False,
                    "arches": {
                        "arm64": {"arch": "arm64", **err_arch},
                        "x86_64": {"arch": "x86_64", **err_arch},
                    },
                }
            )
            failed = True
            continue

        res = run_probe(rel_path, flags, timeout_s, out_dir, x86_supported, x86_detail)
        if not res["passed"]:
            failed = True
            arches: Dict[str, Dict[str, object]] = res["arches"]  # type: ignore[assignment]
            for arch in TARGET_ARCHES:
                ares = arches[arch]
                if not ares["passed"]:
                    diag = str(ares.get("diag", "")).strip()
                    if diag:
                        print(f"--- {rel_path} [{arch}] diagnostics ---", file=sys.stderr)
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
