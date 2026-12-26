#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Targeted PR / ticket proof runner for EdenOS.
# - Builds ONLY the changed/specified targets (never a full world build).
# - Boots NO VM unless --boot-vm is explicitly passed.
# - Supports --exempt-base-fail "<reason>" for refactors, docs, and build changes.
# - Writes full build/test output to log files and prints only result, first error,
#   and last 40 lines on failure.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || (CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd))
if [ -d "$REPO_ROOT/../build" ]; then
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/../build" && pwd)
elif [ -d "$REPO_ROOT/../../build" ]; then
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/../../build" && pwd)
else
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/.." && pwd)/build
fi

BASE_REF="origin/main"
HEAD_REF="HEAD"
ARCH="arm64"
OUT_DIR=""
TARGET_CMDS=""
BIN_SPECS=""
TEST_CMD=""
BASE_LOG=""
MACOS_LOG=""
ASAN_TEST=""
EXEMPT_BASE_FAIL=""
EXEMPT_SET=0
BOOT_VM=0
VM_GATE=""
STRICT_LINT=0
SKIP_FORMAT=0
SKIP_VERIFY_CODE=0

usage() {
    cat <<'EOF'
Usage: sh tools/dev/prove-pr.sh [options]

Options:
  --base <ref>                  Base git ref for changed files (default: origin/main)
  --head <ref>                  Head git ref (default: HEAD; working tree edits included)
  --target-cmd "<cmd>"          Targeted build command for changed target (repeatable)
  --bin <arch>:<path>           Run verify-bin.sh on a built binary (repeatable)
  --asan <test.c>               Run verify-code.sh --asan on a host unit test
  --test-cmd "<cmd>"            Host/headless test command to run on HEAD
  --base-log <path>             Pre-captured log proving test failed on base
  --macos-log <path>            macOS reference CHECK log for compare-parity.py
  --arch <arm64|x86_64>         Architecture label for parity comparison (default: arm64)
  --exempt-base-fail "<reason>" Exempt base-failure requirement (refactors/docs/build)
  --boot-vm                     Explicitly opt in to running --vm-gate (default: NO VM)
  --vm-gate <script>            VM gate script to run (requires --boot-vm)
  --strict-lint                 Treat anti-cheat-lint.py findings as blocking
  --skip-format                 Skip check-format.sh
  --skip-verify-code            Skip verify-code.sh
  --out <dir>                   Output directory for logs and SUMMARY.md
  -h, --help                    Show this help
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --base) BASE_REF="$2"; shift 2 ;;
        --head) HEAD_REF="$2"; shift 2 ;;
        --target-cmd)
            if [ -n "$TARGET_CMDS" ]; then
                TARGET_CMDS="$TARGET_CMDS
$2"
            else
                TARGET_CMDS="$2"
            fi
            shift 2 ;;
        --bin)
            if [ -n "$BIN_SPECS" ]; then
                BIN_SPECS="$BIN_SPECS
$2"
            else
                BIN_SPECS="$2"
            fi
            shift 2 ;;
        --asan) ASAN_TEST="$2"; shift 2 ;;
        --test-cmd) TEST_CMD="$2"; shift 2 ;;
        --base-log) BASE_LOG="$2"; shift 2 ;;
        --macos-log) MACOS_LOG="$2"; shift 2 ;;
        --arch) ARCH="$2"; shift 2 ;;
        --exempt-base-fail) EXEMPT_BASE_FAIL="$2"; EXEMPT_SET=1; shift 2 ;;
        --boot-vm) BOOT_VM=1; shift ;;
        --vm-gate) VM_GATE="$2"; shift 2 ;;
        --strict-lint) STRICT_LINT=1; shift ;;
        --skip-format) SKIP_FORMAT=1; shift ;;
        --skip-verify-code) SKIP_VERIFY_CODE=1; shift ;;
        --out) OUT_DIR="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "ERROR: unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

if [ -n "$VM_GATE" ] && [ "$BOOT_VM" -ne 1 ]; then
    echo "ERROR: --vm-gate requires explicit --boot-vm (prove-pr.sh never boots a VM unless asked)." >&2
    exit 2
fi

if [ "$EXEMPT_SET" -eq 1 ] && [ -z "$(printf '%s' "$EXEMPT_BASE_FAIL" | tr -d '[:space:]')" ]; then
    echo "ERROR: --exempt-base-fail requires a non-empty reason (e.g., 'refactor only' or 'docs/build change')." >&2
    exit 2
fi

BRANCH=$(git -C "$REPO_ROOT" rev-parse --abbrev-ref HEAD 2>/dev/null || echo "detached")
SAFE_BRANCH=$(printf '%s' "$BRANCH" | tr '/ ' '__')
TS=$(date +%Y%m%d-%H%M%S)
if [ -z "$OUT_DIR" ]; then
    OUT_DIR="$DEFAULT_BUILD/evidence/prove-${SAFE_BRANCH}-${TS}"
fi
mkdir -p "$OUT_DIR"
OUT_DIR=$(CDPATH= cd -- "$OUT_DIR" && pwd)
SUMMARY="$OUT_DIR/SUMMARY.md"

FAILS=0
WARNS=0

show_log_tail() {
    _log="$1"
    _first=$(grep -n -iE '(^|[^a-z])(error:|fatal:|FAIL|undefined reference|Assertion .* failed)' "$_log" | head -n 1 || true)
    if [ -n "$_first" ]; then
        echo "  first error: $_first"
    fi
    echo "  --- last 40 lines ($_log) ---"
    tail -n 40 "$_log" | sed 's/^/  | /'
}

run_logged() {
    _label="$1"
    _log="$2"
    shift 2
    if "$@" >"$_log" 2>&1; then
        echo "PASS [$_label] ($_log)"
        printf -- '- **%s**: PASS (`%s`)\n' "$_label" "$_log" >> "$SUMMARY"
        return 0
    else
        _rc=$?
        echo "FAIL [$_label] (exit=$_rc, $_log)"
        show_log_tail "$_log"
        printf -- '- **%s**: FAIL (exit=%d, `%s`)\n' "$_label" "$_rc" "$_log" >> "$SUMMARY"
        FAILS=$((FAILS + 1))
        return 1
    fi
}

# 1. Inventory changed files (branch commits vs base + local staged/unstaged)
CHANGED_LIST="$OUT_DIR/changed-files.txt"
{
    if git -C "$REPO_ROOT" rev-parse --verify "$BASE_REF" >/dev/null 2>&1; then
        git -C "$REPO_ROOT" diff --name-only "$BASE_REF...$HEAD_REF" 2>/dev/null || true
    fi
    git -C "$REPO_ROOT" diff --name-only --cached 2>/dev/null || true
    git -C "$REPO_ROOT" diff --name-only 2>/dev/null || true
} | awk 'NF && !seen[$0]++' > "$CHANGED_LIST"

CHANGED_COUNT=$(wc -l < "$CHANGED_LIST" | tr -d ' ')
HEAD_SHA=$(git -C "$REPO_ROOT" rev-parse --short "$HEAD_REF" 2>/dev/null || echo "unknown")

cat > "$SUMMARY" <<EOF
# PR Proof Summary

- **Branch:** \`$BRANCH\` (\`$HEAD_SHA\`)
- **Base:** \`$BASE_REF\`
- **Changed files:** $CHANGED_COUNT (\`$CHANGED_LIST\`)
- **VM boot:** $( [ "$BOOT_VM" -eq 1 ] && echo "ENABLED (--boot-vm)" || echo "DISABLED (default; no VM booted)" )

## Checks
EOF

echo "=== prove-pr: branch=$BRANCH head=$HEAD_SHA base=$BASE_REF changed=$CHANGED_COUNT ==="
echo "Logs: $OUT_DIR"

# 2. Anti-cheat lint across commits in range + staged changes
LINT_LOG="$OUT_DIR/anti-cheat-lint.log"
LINT_FLAG=""
[ "$STRICT_LINT" -eq 1 ] && LINT_FLAG="--strict"
LINT_RC=0
: > "$LINT_LOG"
if git -C "$REPO_ROOT" rev-parse --verify "$BASE_REF" >/dev/null 2>&1; then
    for _rev in $(git -C "$REPO_ROOT" rev-list --no-merges "$BASE_REF..$HEAD_REF" 2>/dev/null || true); do
        if ! python3 "$REPO_ROOT/tools/dev/anti-cheat-lint.py" --repo "$REPO_ROOT" --commit "$_rev" $LINT_FLAG >>"$LINT_LOG" 2>&1; then
            LINT_RC=1
        fi
    done
fi
if ! python3 "$REPO_ROOT/tools/dev/anti-cheat-lint.py" --repo "$REPO_ROOT" --staged $LINT_FLAG >>"$LINT_LOG" 2>&1; then
    LINT_RC=1
fi
LINT_HITS=$(grep -c '^ANTI-CHEAT ' "$LINT_LOG" 2>/dev/null || true)
if [ "$LINT_RC" -ne 0 ]; then
    echo "FAIL [anti-cheat-lint] ($LINT_HITS finding(s), $LINT_LOG)"
    show_log_tail "$LINT_LOG"
    printf -- '- **anti-cheat-lint**: FAIL (%s finding(s), `%s`)\n' "$LINT_HITS" "$LINT_LOG" >> "$SUMMARY"
    FAILS=$((FAILS + 1))
elif [ "$LINT_HITS" -gt 0 ]; then
    echo "WARN [anti-cheat-lint] ($LINT_HITS warning(s), non-blocking, $LINT_LOG)"
    cat "$LINT_LOG" | sed 's/^/  /'
    printf -- '- **anti-cheat-lint**: WARN (%s warning(s), `%s`)\n' "$LINT_HITS" "$LINT_LOG" >> "$SUMMARY"
    WARNS=$((WARNS + 1))
else
    echo "PASS [anti-cheat-lint] (0 findings)"
    printf -- '- **anti-cheat-lint**: PASS (0 findings, `%s`)\n' "$LINT_LOG" >> "$SUMMARY"
fi

# Collect existing changed C/C++/ObjC files
C_FILES=""
BUILD_SCRIPTS=""
while IFS= read -r _f; do
    [ -z "$_f" ] && continue
    [ ! -f "$REPO_ROOT/$_f" ] && continue
    case "$_f" in
        *.c|*.cc|*.cpp|*.cxx|*.m|*.mm|*.h|*.hpp)
            C_FILES="$C_FILES
$REPO_ROOT/$_f" ;;
    esac
    case "$_f" in
        Makefile|*/Makefile|CMakeLists.txt|*/CMakeLists.txt|tools/build-*.sh|tools/mkimage.sh)
            BUILD_SCRIPTS="$BUILD_SCRIPTS
$_f" ;;
    esac
done < "$CHANGED_LIST"

# 3. Formatting check on staged/changed files
if [ "$SKIP_FORMAT" -eq 0 ] && [ -x "$REPO_ROOT/tools/fleet/check-format.sh" ] && [ -n "$C_FILES" ]; then
    FMT_LOG="$OUT_DIR/check-format.log"
    if git -C "$REPO_ROOT" diff --cached --quiet 2>/dev/null; then
        echo "SKIP [check-format] (no staged files; stage files to check clang-format)"
        printf -- '- **check-format**: SKIP (no staged files)\n' >> "$SUMMARY"
    else
        run_logged "check-format" "$FMT_LOG" sh "$REPO_ROOT/tools/fleet/check-format.sh" --staged || true
    fi
fi

# 4. verify-code.sh on changed C/C++/ObjC files (plus optional --asan)
if [ "$SKIP_VERIFY_CODE" -eq 0 ] && [ -f "$REPO_ROOT/tools/fleet/verify-code.sh" ]; then
    VC_LOG="$OUT_DIR/verify-code.log"
    if [ -n "$C_FILES" ] || [ -n "$ASAN_TEST" ]; then
        set -- sh "$REPO_ROOT/tools/fleet/verify-code.sh"
        OLD_IFS="$IFS"
        IFS='
'
        for _cf in $C_FILES; do
            [ -n "$_cf" ] && set -- "$@" "$_cf"
        done
        IFS="$OLD_IFS"
        if [ -n "$ASAN_TEST" ]; then
            set -- "$@" --asan "$ASAN_TEST"
        fi
        run_logged "verify-code" "$VC_LOG" "$@" || true
    else
        echo "SKIP [verify-code] (no changed C/C++/ObjC files and no --asan)"
        printf -- '- **verify-code**: SKIP (no C/C++/ObjC changes)\n' >> "$SUMMARY"
    fi
fi

# 5. macbuild-audit.py if build scripts changed
if [ -n "$BUILD_SCRIPTS" ] && [ -f "$REPO_ROOT/tools/macbuild-audit.py" ]; then
    MBA_LOG="$OUT_DIR/macbuild-audit.log"
    run_logged "macbuild-audit" "$MBA_LOG" python3 "$REPO_ROOT/tools/macbuild-audit.py" || true
fi

# 6. Targeted build commands ONLY (never a full world build)
if [ -n "$TARGET_CMDS" ]; then
    _idx=0
    OLD_IFS="$IFS"
    IFS='
'
    for _cmd in $TARGET_CMDS; do
        [ -z "$_cmd" ] && continue
        _idx=$((_idx + 1))
        _blog="$OUT_DIR/target-build-${_idx}.log"
        run_logged "target-build-${_idx}" "$_blog" sh -c "cd \"$REPO_ROOT\" && $_cmd" || true
    done
    IFS="$OLD_IFS"
else
    # Report detected component directories containing Makefiles so author knows what to target.
    _dirs=$(awk -F/ 'NF>1 {print $1"/"$2}' "$CHANGED_LIST" | sort -u | head -n 10 | tr '\n' ' ')
    echo "INFO [target-build] no --target-cmd supplied (never runs full world build); touched areas: ${_dirs:-root}"
    printf -- '- **target-build**: SKIP (no `--target-cmd`; never runs full world build)\n' >> "$SUMMARY"
fi

# 7. verify-bin.sh on specified built binaries
if [ -n "$BIN_SPECS" ]; then
    _bidx=0
    OLD_IFS="$IFS"
    IFS='
'
    for _spec in $BIN_SPECS; do
        [ -z "$_spec" ] && continue
        _bidx=$((_bidx + 1))
        _barch="${_spec%%:*}"
        _bpath="${_spec#*:}"
        _vlog="$OUT_DIR/verify-bin-${_bidx}.log"
        run_logged "verify-bin-${_bidx} ($_barch)" "$_vlog" sh "$REPO_ROOT/tools/fleet/verify-bin.sh" "$_barch" "$_bpath" || true
    done
    IFS="$OLD_IFS"
fi

# 8. Test execution, base-failure proof (or explicit exemption), and parity table
HEAD_TEST_LOG=""
if [ -n "$TEST_CMD" ]; then
    HEAD_TEST_LOG="$OUT_DIR/test-head.log"
    run_logged "test-head" "$HEAD_TEST_LOG" sh -c "cd \"$REPO_ROOT\" && $TEST_CMD" || true
fi

if [ -n "$EXEMPT_BASE_FAIL" ]; then
    echo "PASS [base-fail-proof] EXEMPT ($EXEMPT_BASE_FAIL)"
    printf -- '- **base-fail-proof**: EXEMPT (%s)\n' "$EXEMPT_BASE_FAIL" >> "$SUMMARY"
elif [ -n "$BASE_LOG" ]; then
    if [ ! -f "$BASE_LOG" ]; then
        echo "FAIL [base-fail-proof] base log not found: $BASE_LOG"
        printf -- '- **base-fail-proof**: FAIL (missing `%s`)\n' "$BASE_LOG" >> "$SUMMARY"
        FAILS=$((FAILS + 1))
    elif grep -qE '(^CHECK [^:]+: FAIL|FAILS=[1-9]|(^|[^A-Za-z0-9_])FAIL([^A-Za-z0-9_]|$)|exit=[1-9])' "$BASE_LOG"; then
        _abs_base=$(CDPATH= cd -- "$(dirname -- "$BASE_LOG")" && pwd)/$(basename -- "$BASE_LOG")
        echo "PASS [base-fail-proof] verified failure on base ($_abs_base)"
        printf -- '- **base-fail-proof**: PASS (base failure logged at `%s`)\n' "$_abs_base" >> "$SUMMARY"
    else
        echo "FAIL [base-fail-proof] base log does not show a failing check: $BASE_LOG"
        printf -- '- **base-fail-proof**: FAIL (no failure marker in `%s`)\n' "$BASE_LOG" >> "$SUMMARY"
        FAILS=$((FAILS + 1))
    fi
elif [ -n "$TEST_CMD" ]; then
    echo "FAIL [base-fail-proof] --test-cmd given without --base-log or --exempt-base-fail \"<reason>\""
    printf -- '- **base-fail-proof**: FAIL (provide `--base-log` or `--exempt-base-fail "<reason>"`)\n' >> "$SUMMARY"
    FAILS=$((FAILS + 1))
fi

if [ -n "$MACOS_LOG" ] && [ -n "$HEAD_TEST_LOG" ] && [ -f "$REPO_ROOT/tools/tests/compare-parity.py" ]; then
    PARITY_MD="$OUT_DIR/parity-table.md"
    _before_log="/dev/null"
    if [ -n "$BASE_LOG" ] && [ -f "$BASE_LOG" ]; then
        _before_log="$BASE_LOG"
    fi
    run_logged "compare-parity" "$PARITY_MD" python3 "$REPO_ROOT/tools/tests/compare-parity.py" --arch "$ARCH" "$MACOS_LOG" "$_before_log" "$HEAD_TEST_LOG" || true
fi

# 9. Optional VM gate (ONLY when --boot-vm is explicitly set)
if [ "$BOOT_VM" -eq 1 ] && [ -n "$VM_GATE" ]; then
    VM_LOG="$OUT_DIR/vm-gate.log"
    run_logged "vm-gate" "$VM_LOG" sh -c "cd \"$REPO_ROOT\" && $VM_GATE" || true
elif [ "$BOOT_VM" -eq 1 ]; then
    echo "WARN [vm-gate] --boot-vm passed without --vm-gate <script>"
    WARNS=$((WARNS + 1))
else
    echo "SKIP [vm-gate] no VM booted (pass --boot-vm --vm-gate <script> only when requested)"
    printf -- '- **vm-gate**: SKIP (no VM booted)\n' >> "$SUMMARY"
fi

echo "=== prove-pr: FAILS=$FAILS WARNS=$WARNS summary=$SUMMARY ==="
if [ "$FAILS" -gt 0 ]; then
    exit 1
fi
exit 0
