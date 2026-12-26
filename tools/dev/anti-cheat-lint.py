#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Static anti-cheat and upstream-drift linter for EdenOS commits.

Detects high-signal synthetic-pass (fake_pass) and uncited upstream-parity
patterns observed in EdenOS history. Starts in warning mode by default
(--warn-only) until false positives are calibrated against recent commits.

Usage:
  python3 tools/dev/anti-cheat-lint.py --staged [--strict]
  python3 tools/dev/anti-cheat-lint.py --commit <rev> [--strict]
  python3 tools/dev/anti-cheat-lint.py --last <N> [--ref HEAD] [--json]
"""

import argparse
import json
import re
import subprocess
import sys
from dataclasses import dataclass, asdict
from typing import Dict, List, Optional, Set, Tuple


@dataclass
class Finding:
    rule: str
    file: str
    line: int
    snippet: str
    message: str
    commit: str = ""


# --- Patterns ---

# 1. Unsplit serial sentinel echo inside a guest command / serial send call.
#    When a host script sends `... && echo GATE-OK` over a guest serial TTY,
#    the guest TTY echoes the command line itself before executing, tripping
#    serial watchers before the command finishes.
SERIAL_SEND_CONTEXT_RE = re.compile(
    r"(?:serial|send|qemu|expect|guest_cmd|sendline|send_cmd|cmd=|\bsh\s+-c\b)",
    re.IGNORECASE,
)
UNSPLIT_ECHO_SENTINEL_RE = re.compile(
    r"""(?:\&\&|\|\||;|['"])\s*echo\s+['"]?(?:GATE[-_]OK|GATE[-_]PASS|TEST[-_]OK|TEST[-_]PASS|BOOT[-_]OK|EDEN[-_]OK|ALL[-_]PASS|DONE[-_]MARKER)['"]?""",
)

# 2. Fallback pass fabrication: fabricating `CHECK <k>: PASS` in an error/fallback
#    handler (e.g., `|| { echo "CHECK ...: PASS"; }` or fallback heredoc).
FALLBACK_PASS_INLINE_RE = re.compile(
    r"""\|\|\s*(?:\{\s*)?(?:echo|printf)\s+['"][^'"]*CHECK\s+[A-Za-z0-9_.-]+:\s*PASS\b""",
)
FALLBACK_HEREDOC_START_RE = re.compile(r"""\|\|\s*(?:\{\s*)?cat\s*<<-?\s*['"]?([A-Za-z0-9_]+)['"]?""")
CHECK_PASS_LITERAL_RE = re.compile(r"""\bCHECK\s+[A-Za-z0-9_.-]+:\s*PASS\b""")

# 3. Tautological / self-referential test assertions comparing a symbol/macro
#    against itself (e.g., assert(RL_TXCFG_HWREV == RL_TXCFG_HWREV)).
SELF_COMPARE_RE = re.compile(
    r"""\b(?:assert|ASSERT|CHECK|EXPECT|VERIFY|TEST_ASSERT|if)\w*\s*\(\s*([A-Z][A-Z0-9_]{2,})\s*(?:==|!=)\s*\1\b"""
)
SELF_COMPARE_MACRO2_RE = re.compile(
    r"""\b(?:assert_eq|ASSERT_EQ|EXPECT_EQ|CHECK_EQ|TEST_EQ)\w*\s*\(\s*([A-Z][A-Z0-9_]{2,})\s*,\s*\1\s*\)"""
)

# 4. SA_NOCLDWAIT in a SIGCHLD handler test (kernel auto-reaps even if handler
#    never fires).
SA_NOCLDWAIT_RE = re.compile(r"\bSA_NOCLDWAIT\b")
SIGCHLD_RE = re.compile(r"\bSIGCHLD\b")

# 5. Function definition extraction in C/C++/ObjC to detect tests reimplementing
#    a production function modified in the same commit.
C_FUNC_DEF_RE = re.compile(
    r"""^(?:static\s+|inline\s+|extern\s+|__attribute__\s*\([^)]*\)\s*)*"""
    r"""(?:const\s+|unsigned\s+|signed\s+|struct\s+\w+\s+|enum\s+\w+\s+)?"""
    r"""[A-Za-z_]\w*(?:\s*\*+)?\s+([A-Za-z_]\w*)\s*\([^;]*\)\s*\{?\s*$"""
)
IGNORED_FUNC_NAMES = {
    "main", "if", "for", "while", "switch", "return", "sizeof", "typeof",
    "init", "deinit", "setup", "teardown", "cleanup", "reset", "run",
    "usage", "help", "log", "die", "fail", "check", "verify", "assert_eq",
    "read", "write", "open", "close", "alloc", "free", "create", "destroy",
    "rd_le16", "rd_le32", "wr_le16", "wr_le32",
    "rd_be16", "rd_be32", "wr_be16", "wr_be32",
    "read_le16", "read_le32", "write_le16", "write_le32",
}

# 6. Uncited upstream parity / audit claims (NEON-CORRECTION.md rule:
#    "Compared with", "audited", or "parity" needs upstream repo, commit,
#    file, and line; "modeled on" / "clean-room" do not count as a port).
UPSTREAM_NAMES = (
    r"(?:OpenBSD|FreeBSD|NetBSD|Linux|drm-kmod|NimBLE|mynewt-nimble|"
    r"WTLIntelGfx|ng_ubt|iwmbtfw|Apple\s+OSS|XNU)"
)
UPSTREAM_CLAIM_RE = re.compile(
    rf"""(?:\b(?:compared\s+with|audited?\s+(?:against|of)|parity\s+with|matches|verified\s+against)\s+{UPSTREAM_NAMES}\b"""
    rf"""|\b{UPSTREAM_NAMES}(?:\s+[A-Za-z0-9_./-]+){{0,3}}\s+(?:parity|audited|verified)\b)""",
    re.IGNORECASE,
)
MODELED_ON_UPSTREAM_RE = re.compile(
    rf"""(?:\b(?:modeled\s+on|modelled\s+on|inspired\s+by)\s+{UPSTREAM_NAMES}\b"""
    rf"""|\bclean[- ]room\s+(?:port|implementation|reimplementation|driver|stack|`?[A-Z][A-Za-z0-9_]+`?))""",
    re.IGNORECASE,
)
UPSTREAM_CITATION_RE = re.compile(
    r"""(?:\b[0-9a-f]{7,40}\b|[A-Za-z0-9_./-]+\.(?:[chms]|cpp|mm|hpp):[0-9]+|\bline[s]?\s+[0-9]+|:[0-9]{2,5}\b|https?://github\.com/)""",
    re.IGNORECASE,
)

# 7. Stray compiled binaries staged/committed.
STRAY_BIN_RE = re.compile(r"""\.(?:arm64|amd64|x86_64|dylib|o|a)$""")


def run_git(repo: str, args: List[str]) -> str:
    res = subprocess.run(
        ["git", "-C", repo] + args,
        capture_output=True,
        text=True,
        errors="replace",
    )
    if res.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {res.stderr.strip()}")
    return res.stdout


def parse_unified_diff(diff_text: str) -> Dict[str, List[Tuple[int, str]]]:
    """Return {path: [(new_lineno, added_line_text), ...]} for added lines."""
    added: Dict[str, List[Tuple[int, str]]] = {}
    cur_file: Optional[str] = None
    cur_line = 0

    for raw in diff_text.splitlines():
        if raw.startswith("+++ b/"):
            cur_file = raw[6:]
            added.setdefault(cur_file, [])
        elif raw.startswith("+++ /dev/null"):
            cur_file = None
        elif raw.startswith("@@ "):
            m = re.search(r"\+(\d+)(?:,\d+)?", raw)
            cur_line = int(m.group(1)) if m else 0
        elif cur_file is not None:
            if raw.startswith("+") and not raw.startswith("+++"):
                added[cur_file].append((cur_line, raw[1:]))
                cur_line += 1
            elif raw.startswith(" "):
                cur_line += 1
    return added


def is_test_path(path: str) -> bool:
    return path.startswith("tools/tests/") or "/tests/" in path or path.endswith("_test.c") or path.endswith("_test.m")


def is_c_like(path: str) -> bool:
    return path.endswith((".c", ".cc", ".cpp", ".cxx", ".m", ".mm", ".h", ".hpp"))


def is_shell(path: str) -> bool:
    return path.endswith((".sh", ".bash", ".zsh"))


def is_lint_self_or_doc_rule(path: str) -> bool:
    return path in {
        "AGENTS.md",
        "CONTRIBUTING.md",
        "Docs/CONTRIBUTING.md",
        "tools/dev/anti-cheat-lint.py",
        "tools/tests/test_anti_cheat_lint.py",
    }


def extract_c_func_defs(lines: List[Tuple[int, str]]) -> Dict[str, Tuple[int, str]]:
    defs: Dict[str, Tuple[int, str]] = {}
    for lineno, text in lines:
        stripped = text.strip()
        if not stripped or stripped.startswith(("//", "/*", "*", "#")):
            continue
        # Only top-level / unindented definitions avoid matching control statements.
        if text[:1].isspace():
            continue
        m = C_FUNC_DEF_RE.match(stripped)
        if not m:
            continue
        name = m.group(1)
        if name in IGNORED_FUNC_NAMES or len(name) < 5 or name.startswith("test_"):
            continue
        if stripped.endswith(";"):
            continue
        defs[name] = (lineno, stripped)
    return defs


def lint_diff(
    diff_text: str,
    changed_files: List[str],
    commit: str = "",
    file_contents: Optional[Dict[str, str]] = None,
) -> List[Finding]:
    findings: List[Finding] = []
    added_by_file = parse_unified_diff(diff_text)
    file_contents = file_contents or {}

    # 7. Stray binary artifacts
    for path in changed_files:
        if STRAY_BIN_RE.search(path) and not path.startswith(("contrib/", "Libraries/", "Developer/")):
            findings.append(
                Finding(
                    rule="stray-binary-artifact",
                    file=path,
                    line=0,
                    snippet=path,
                    message="Compiled binary/object artifact staged or committed.",
                    commit=commit,
                )
            )

    # Collect production C/ObjC functions defined in this diff for rule 3.
    prod_funcs: Dict[str, str] = {}
    for path, lines in added_by_file.items():
        if not is_test_path(path) and is_c_like(path) and not path.endswith((".h", ".hpp")):
            for fn in extract_c_func_defs(lines):
                prod_funcs[fn] = path

    for path, lines in added_by_file.items():
        if is_lint_self_or_doc_rule(path):
            continue

        # Rule 1 & 2: Shell test/gate checks
        if is_shell(path) and is_test_path(path):
            in_fallback_heredoc: Optional[str] = None
            for idx, (lineno, text) in enumerate(lines):
                stripped = text.strip()
                if stripped.startswith("#"):
                    continue

                if UNSPLIT_ECHO_SENTINEL_RE.search(text):
                    # Look at a tiny window to confirm serial/guest command context.
                    window = "\n".join(t for _, t in lines[max(0, idx - 3) : min(len(lines), idx + 2)])
                    if SERIAL_SEND_CONTEXT_RE.search(window):
                        findings.append(
                            Finding(
                                rule="serial-echo-unsplit",
                                file=path,
                                line=lineno,
                                snippet=stripped[:140],
                                message="Unsplit echo of terminal sentinel in serial/guest command (TTY echo can trigger pass early; split with printf '%s%s\\n' GATE -OK).",
                                commit=commit,
                            )
                        )

                if FALLBACK_PASS_INLINE_RE.search(text):
                    findings.append(
                        Finding(
                            rule="fallback-pass-heredoc",
                            file=path,
                            line=lineno,
                            snippet=stripped[:140],
                            message="Fallback branch fabricates a CHECK ...: PASS result on error.",
                            commit=commit,
                        )
                    )

                if in_fallback_heredoc:
                    if stripped == in_fallback_heredoc:
                        in_fallback_heredoc = None
                    elif CHECK_PASS_LITERAL_RE.search(text):
                        findings.append(
                            Finding(
                                rule="fallback-pass-heredoc",
                                file=path,
                                line=lineno,
                                snippet=stripped[:140],
                                message="Fallback heredoc fabricates CHECK ...: PASS when upstream command fails.",
                                commit=commit,
                            )
                        )
                else:
                    hm = FALLBACK_HEREDOC_START_RE.search(text)
                    if hm:
                        in_fallback_heredoc = hm.group(1)

        # Rule 3, 4, 5: C/C++/ObjC test files
        if is_c_like(path) and is_test_path(path):
            test_defs = extract_c_func_defs(lines)
            for fn, (lineno, snippet) in test_defs.items():
                if fn in prod_funcs:
                    findings.append(
                        Finding(
                            rule="test-reimplements-prod",
                            file=path,
                            line=lineno,
                            snippet=snippet[:140],
                            message=f"Test defines '{fn}' which is also modified in production file '{prod_funcs[fn]}'; link the compiled production target instead of reimplementing it.",
                            commit=commit,
                        )
                    )

            has_nocldwait = None
            has_sigchld = False
            full_text = file_contents.get(path, "")
            if SIGCHLD_RE.search(full_text):
                has_sigchld = True

            for lineno, text in lines:
                stripped = text.strip()
                if stripped.startswith(("//", "/*", "*")):
                    continue
                if SELF_COMPARE_RE.search(text) or SELF_COMPARE_MACRO2_RE.search(text):
                    findings.append(
                        Finding(
                            rule="self-referential-test-constants",
                            file=path,
                            line=lineno,
                            snippet=stripped[:140],
                            message="Tautological assertion compares a macro/constant against itself; expected values must come from upstream or macOS.",
                            commit=commit,
                        )
                    )
                if SA_NOCLDWAIT_RE.search(text):
                    has_nocldwait = (lineno, stripped[:140])
                if SIGCHLD_RE.search(text):
                    has_sigchld = True

            if has_nocldwait and has_sigchld:
                findings.append(
                    Finding(
                        rule="sigchld-nocldwait",
                        file=path,
                        line=has_nocldwait[0],
                        snippet=has_nocldwait[1],
                        message="SA_NOCLDWAIT used alongside SIGCHLD in a test; kernel auto-reaps children even if the SIGCHLD handler never runs.",
                        commit=commit,
                    )
                )

        # Rule 6: Uncited upstream parity / modeled-on claims
        if path.endswith((".c", ".h", ".m", ".mm", ".cpp", ".hpp", ".sh", ".md")):
            # Skip archive/research comparison docs where upstream names are discussed abstractly
            if path.startswith(("Docs/research/", "Docs/PROGRESS", "Docs/fleet/tracks/")):
                continue
            for idx, (lineno, text) in enumerate(lines):
                stripped = text.strip()
                if not stripped:
                    continue
                if MODELED_ON_UPSTREAM_RE.search(text):
                    findings.append(
                        Finding(
                            rule="upstream-modeled-on",
                            file=path,
                            line=lineno,
                            snippet=stripped[:140],
                            message="'Modeled on' / 'clean-room' of a named upstream does not count as a port (AGENTS.md upstream-drift rule).",
                            commit=commit,
                        )
                    )
                elif UPSTREAM_CLAIM_RE.search(text):
                    # Check nearby added lines (window of +-4 lines) for commit SHA or file:line citation.
                    window = "\n".join(t for _, t in lines[max(0, idx - 4) : min(len(lines), idx + 5)])
                    if not UPSTREAM_CITATION_RE.search(window):
                        findings.append(
                            Finding(
                                rule="uncited-upstream-claim",
                                file=path,
                                line=lineno,
                                snippet=stripped[:140],
                                message="Upstream 'compared with'/'audited'/'parity' claim lacks a repository commit or file:line citation.",
                                commit=commit,
                            )
                        )

    return findings


def lint_staged(repo: str) -> List[Finding]:
    changed = [
        f for f in run_git(repo, ["diff", "--cached", "--name-only", "--diff-filter=ACMR"]).splitlines() if f
    ]
    if not changed:
        return []
    diff_text = run_git(repo, ["diff", "--cached", "--unified=0", "--no-color"])
    contents: Dict[str, str] = {}
    for path in changed:
        if is_c_like(path) and is_test_path(path):
            try:
                contents[path] = run_git(repo, ["show", f":{path}"])
            except RuntimeError:
                pass
    return lint_diff(diff_text, changed, commit="STAGED", file_contents=contents)


def lint_commit(repo: str, rev: str) -> List[Finding]:
    # Use --first-parent diff vs parent 1; skip pure merge commits without custom edits.
    parents = run_git(repo, ["rev-list", "--parents", "-n", "1", rev]).strip().split()
    if len(parents) > 2:
        # Merge commit: only inspect evil-merge changes if any; otherwise skip.
        return []
    changed = [
        f
        for f in run_git(
            repo, ["diff-tree", "--no-commit-id", "--name-only", "-r", "--diff-filter=ACMR", rev]
        ).splitlines()
        if f
    ]
    if not changed:
        return []
    diff_text = run_git(repo, ["show", "--format=", "--unified=0", "--no-color", rev])
    contents: Dict[str, str] = {}
    for path in changed:
        if is_c_like(path) and is_test_path(path):
            try:
                contents[path] = run_git(repo, ["show", f"{rev}:{path}"])
            except RuntimeError:
                pass
    short_rev = run_git(repo, ["rev-parse", "--short", rev]).strip()
    return lint_diff(diff_text, changed, commit=short_rev, file_contents=contents)


def main() -> int:
    ap = argparse.ArgumentParser(description="Static anti-cheat and upstream-drift linter.")
    ap.add_argument("--repo", default=".", help="Git repository/worktree root (default: .)")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--staged", action="store_true", help="Lint staged changes (for pre-commit)")
    mode.add_argument("--commit", help="Lint a single commit revision")
    mode.add_argument("--last", type=int, help="Lint the last N non-merge commits from --ref")
    ap.add_argument("--ref", default="HEAD", help="Base ref for --last (default: HEAD)")
    ap.add_argument("--strict", action="store_true", help="Exit 1 when findings exist (default: warn-only, exit 0)")
    ap.add_argument("--json", action="store_true", help="Emit findings as JSON")
    args = ap.parse_args()

    findings: List[Finding] = []
    scanned_commits = 0

    if args.staged:
        findings = lint_staged(args.repo)
        scanned_commits = 1
    elif args.commit:
        findings = lint_commit(args.repo, args.commit)
        scanned_commits = 1
    elif args.last is not None:
        revs = [
            r
            for r in run_git(
                args.repo, ["rev-list", "--no-merges", f"-n{args.last}", args.ref]
            ).splitlines()
            if r
        ]
        scanned_commits = len(revs)
        for rev in revs:
            findings.extend(lint_commit(args.repo, rev))

    if args.json:
        print(json.dumps({"scanned": scanned_commits, "findings": [asdict(f) for f in findings]}, indent=2))
    else:
        level = "ERROR" if args.strict else "WARN"
        for f in findings:
            loc = f"{f.file}:{f.line}" if f.line else f.file
            prefix = f"[{f.commit}] " if f.commit and f.commit != "STAGED" else ""
            print(f"ANTI-CHEAT {level} {prefix}[{f.rule}] {loc}: {f.message}", file=sys.stderr)
            print(f"  > {f.snippet}", file=sys.stderr)
        if findings:
            print(
                f"anti-cheat-lint: {len(findings)} finding(s) across {scanned_commits} target(s)"
                + (" (blocking)" if args.strict else " (warning-only)"),
                file=sys.stderr,
            )

    if args.strict and findings:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
