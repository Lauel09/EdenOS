#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# check-format.sh -- Diff-scoped clang-format checker for Eden-owned C/C++/ObjC code.
#
# Never touches vendored Apple APSL, FreeBSD BSD/, LLVM, or contrib/ trees.
# In --staged mode (used by pre-commit), checks ONLY the newly added/modified line
# ranges in staged hunks so legacy formatting is never churned while new code stays
# 100% uniform across all contributors and AI slots.
#
# Usage:
#   sh tools/fleet/check-format.sh --staged
#   sh tools/fleet/check-format.sh [--fix] <file1> [file2 ...]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD_DIR=$(CDPATH= cd -- "$REPO/../build" 2>/dev/null && pwd -P || echo "$REPO/../build")

find_clang_format() {
    if command -v clang-format >/dev/null 2>&1; then
        command -v clang-format
        return 0
    fi
    _brew_llvm=""
    if command -v brew >/dev/null 2>&1; then
        _brew_llvm=$(brew --prefix llvm 2>/dev/null || true)
    fi
    for cand in \
        ${_brew_llvm:+"$_brew_llvm/bin/clang-format"} \
        "$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang-format" \
        "$BUILD_DIR/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang-format"; do
        if [ -x "$cand" ]; then
            echo "$cand"
            return 0
        fi
    done
    return 1
}

CF=$(find_clang_format || true)
if [ -z "$CF" ]; then
    echo "check-format: clang-format not found; skipping." >&2
    exit 0
fi

is_eden_owned_c() {
    case "$1" in
        CoreServices/*|Applications/*|include/eden/*|Kernel/ravynkern/*|tools/tests/apitests/*|tools/tests/unittests/*)
            case "$1" in
                *.c|*.h|*.cpp|*.cc|*.cxx|*.hpp|*.m|*.mm) return 0 ;;
            esac
            ;;
    esac
    return 1
}

MODE="files"
FIX=0
if [ "${1:-}" = "--staged" ]; then
    MODE="staged"
    shift
elif [ "${1:-}" = "--fix" ]; then
    FIX=1
    shift
elif [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
    echo "Usage: sh tools/fleet/check-format.sh --staged | [--fix] <file...>"
    exit 0
fi

if [ "$MODE" = "staged" ]; then
    python3 - "$REPO" "$CF" <<'PY'
import os, re, subprocess, sys

repo, cf = sys.argv[1], sys.argv[2]

def is_owned(rel):
    prefixes = (
        "CoreServices/",
        "Applications/",
        "include/eden/",
        "Kernel/ravynkern/",
        "tools/tests/apitests/",
        "tools/tests/unittests/",
    )
    exts = (".c", ".h", ".cpp", ".cc", ".cxx", ".hpp", ".m", ".mm")
    return rel.startswith(prefixes) and rel.endswith(exts)

staged = subprocess.check_output(
    ["git", "-C", repo, "diff", "--cached", "--name-only", "--diff-filter=ACM"],
    text=True,
).splitlines()

targets = [f for f in staged if is_owned(f)]

# When merging origin/main, files whose staged blob already equals the one in
# MERGE_HEAD are main's own (already checked) code; do not re-check them.
skipped = 0
merge_head = subprocess.run(
    ["git", "-C", repo, "rev-parse", "--verify", "-q", "MERGE_HEAD"],
    capture_output=True,
    text=True,
).stdout.strip()
merge_on_main = False
if merge_head:
    on_main = subprocess.run(
        ["git", "-C", repo, "merge-base", "--is-ancestor", merge_head, "origin/main"],
        capture_output=True,
    )
    merge_on_main = on_main.returncode == 0
kept = []
for rel in targets:
    if merge_on_main:
        staged_blob = subprocess.run(
            ["git", "-C", repo, "rev-parse", "-q", ":" + rel],
            capture_output=True,
            text=True,
        ).stdout.strip()
        merge_blob = subprocess.run(
            ["git", "-C", repo, "rev-parse", "-q", "MERGE_HEAD:" + rel],
            capture_output=True,
            text=True,
        ).stdout.strip()
        if staged_blob and staged_blob == merge_blob:
            skipped += 1
            continue
    kept.append(rel)
targets = kept
if not targets:
    print(f"CHECK-FORMAT: PASS ({skipped} file(s) identical to MERGE_HEAD, none to check)")
    sys.exit(0)

failed = []
hunk_re = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@")

for rel in targets:
    diff = subprocess.check_output(
        ["git", "-C", repo, "diff", "--cached", "-U0", "--", rel],
        text=True,
        errors="replace",
    )
    ranges = []
    for line in diff.splitlines():
        m = hunk_re.match(line)
        if m:
            start = int(m.group(1))
            count = int(m.group(2)) if m.group(2) is not None else 1
            if count > 0:
                ranges.append(f"--lines={start}:{start + count - 1}")
    if not ranges:
        continue
    # Read staged blob so unstaged working-tree edits don't taint the check
    blob = subprocess.check_output(["git", "-C", repo, "show", f":{rel}"])
    cmd = [cf, "--style=file", f"--assume-filename={os.path.join(repo, rel)}", "--dry-run", "--Werror"] + ranges
    p = subprocess.run(cmd, input=blob, cwd=repo, capture_output=True)
    if p.returncode != 0:
        failed.append((rel, p.stderr.decode("utf-8", errors="replace").strip()))

if failed:
    for rel, err in failed:
        print(f"FORMAT DRIFT: {rel}", file=sys.stderr)
        if err:
            for l in err.splitlines()[:8]:
                print(f"  {l}", file=sys.stderr)
    print(
        f"CHECK-FORMAT: FAIL ({len(failed)} file(s)). Fix with: "
        f"sh tools/fleet/check-format.sh --fix <file>",
        file=sys.stderr,
    )
    sys.exit(1)

print(
    f"CHECK-FORMAT: PASS ({len(targets)} staged Eden-owned file(s)"
    + (f", {skipped} identical to MERGE_HEAD" if skipped else "")
    + ")"
)
PY
    exit 0
fi

[ $# -gt 0 ] || { echo "Usage: sh tools/fleet/check-format.sh --staged | [--fix] <file...>" >&2; exit 2; }

FAILS=0
for f in "$@"; do
    rel="${f#"$REPO/"}"
    if ! is_eden_owned_c "$rel"; then
        echo "check-format: skipping non-Eden-owned file: $rel"
        continue
    fi
    abs="$f"
    case "$abs" in /*) ;; *) abs="$REPO/$f" ;; esac
    if [ "$FIX" -eq 1 ]; then
        "$CF" --style=file -i "$abs"
        echo "formatted: $rel"
    else
        if ! "$CF" --style=file --dry-run --Werror "$abs"; then
            FAILS=$((FAILS + 1))
        fi
    fi
done

if [ "$FAILS" -ne 0 ]; then
    echo "CHECK-FORMAT: FAIL ($FAILS file(s))" >&2
    exit 1
fi
echo "CHECK-FORMAT: PASS"
exit 0
