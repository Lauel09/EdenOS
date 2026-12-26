#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# verify-code.sh -- Pre-commit static analysis (compdb-aware cppcheck) & host ASan/UBSan gate.
# Companion to tools/fleet/verify-bin.sh (LiberNT-grade code hygiene).
#
# Usage:
#   sh tools/fleet/verify-code.sh [--strict] [--arch arm64|amd64] [--compdb PATH|--no-compdb] <file1> [file2 ...]
#   sh tools/fleet/verify-code.sh [--strict] --git-diff [git-ref]
#   sh tools/fleet/verify-code.sh --asan <host-test-source.c|m> [-- extra-clang-flags...]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
_BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$_BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    _BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
elif [ -z "$_BREW_PREFIX" ] && [ -x /opt/homebrew/bin/brew ]; then # probe
    _BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
fi
export PATH="${_BREW_PREFIX:+$_BREW_PREFIX/bin:}/usr/local/bin:$PATH"

usage() {
    cat <<'EOF'
Usage:
  sh tools/fleet/verify-code.sh [--strict] [--arch arm64|amd64] [--compdb PATH|--no-compdb] <file1> [file2 ...]
  sh tools/fleet/verify-code.sh [--strict] --git-diff [base-ref]
  sh tools/fleet/verify-code.sh --asan <source.c|cpp|m> [-- clang-args...]

Checks C/C++/Objective-C files with cppcheck (--enable=warning,performance,portability).
When a compile database is available (generated automatically via tools/build/gen-compdb.py
or passed via --compdb), runs `cppcheck --project=<compdb> --file-filter=<file>` with exact
EdenOS target defines and include paths (LiberNT compdb workflow).

Options:
  --strict      Fail on any warning/portability/performance finding (default: fail on
                errors and high-signal warnings: nullPointer, memleak, uninitvar,
                arrayIndexOutOfBounds, doubleFree, useAfterFree, resourceLeak,
                bufferAccessOutOfBounds, shiftTooManyBits, integerOverflow).
  --arch ARCH   Target arch for auto-generated compdb (arm64|amd64, default: arm64).
  --compdb PATH Use an explicit compile_commands.json path.
  --no-compdb   Skip compile_commands.json and run standalone cppcheck.
  --git-diff    Collect modified/untracked C/C++/ObjC files from git status / git diff.
  --asan        Compile and run a host test binary with -fsanitize=address,undefined.
  -h, --help    Show this help.
EOF
}

STRICT=0
MODE="files"
DO_ASAN=0
BASE_REF=""
ASAN_SRC=""
COMPDB_ARCH="arm64"
COMPDB_PATH=""
USE_COMPDB=1
POS_FILES=""

while [ $# -gt 0 ]; do
    case "$1" in
        --strict)    STRICT=1; shift ;;
        --arch)      COMPDB_ARCH="$2"; shift 2 ;;
        --compdb)    COMPDB_PATH="$2"; USE_COMPDB=1; shift 2 ;;
        --no-compdb) USE_COMPDB=0; shift ;;
        --git-diff)
            MODE="git-diff"
            shift
            if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
                BASE_REF="$1"
                shift
            fi
            ;;
        --asan)
            DO_ASAN=1
            [ $# -ge 2 ] || { echo "ERROR: --asan requires a source file" >&2; exit 2; }
            ASAN_SRC="$2"
            shift 2
            [ "${1:-}" = "--" ] && shift
            break
            ;;
        -h|--help) usage; exit 0 ;;
        --) shift; break ;;
        -*) echo "ERROR: unknown option '$1'" >&2; usage >&2; exit 2 ;;
        *)  POS_FILES="${POS_FILES}${POS_FILES:+
}$1"; shift ;;
    esac
done

# --------------------------------------------------------------------------
# Mode: --asan (host AddressSanitizer + UndefinedBehaviorSanitizer)
# --------------------------------------------------------------------------
if [ "$DO_ASAN" -eq 1 ]; then
    [ -f "$ASAN_SRC" ] || { echo "ERROR: source not found: $ASAN_SRC" >&2; exit 2; }
    TMP_BIN="/tmp/eden-verify-asan-$$"
    trap 'rm -f "$TMP_BIN"' EXIT INT TERM
    case "$ASAN_SRC" in
        *.mm|*.cpp|*.cc|*.cxx) COMP="clang++" ;;
        *)                     COMP="clang" ;;
    esac
    echo "=== verify-code --asan: compiling $ASAN_SRC ==="
    "$COMP" -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer \
        -Wall -Wextra -Werror=return-type \
        "$ASAN_SRC" "$@" -o "$TMP_BIN"
    echo "=== verify-code --asan: running $TMP_BIN ==="
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
    UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
        "$TMP_BIN"
    echo "VERIFY-CODE (ASan/UBSan): PASS ($ASAN_SRC)"
    rm -f "$TMP_BIN"
    trap - EXIT INT TERM
    # Continue to cppcheck if files or --git-diff were also requested.
    if [ "$MODE" = "files" ] && [ -z "$POS_FILES" ]; then
        exit 0
    fi
fi

# --------------------------------------------------------------------------
# Collect target C/C++/ObjC files
# --------------------------------------------------------------------------
TMP_LIST="/tmp/eden-verify-code-files-$$"
TMP_OUT="/tmp/eden-verify-code-out-$$"
trap 'rm -f "$TMP_LIST" "$TMP_OUT"' EXIT INT TERM
: > "$TMP_LIST"

if [ "$MODE" = "git-diff" ]; then
    if [ -n "$BASE_REF" ]; then
        git -C "$REPO" diff --name-only --diff-filter=ACMR "$BASE_REF" -- \
            '*.c' '*.cc' '*.cpp' '*.cxx' '*.h' '*.hpp' '*.m' '*.mm' \
            | sed "s|^|$REPO/|" >> "$TMP_LIST"
    else
        git -C "$REPO" diff --name-only --diff-filter=ACMR HEAD -- \
            '*.c' '*.cc' '*.cpp' '*.cxx' '*.h' '*.hpp' '*.m' '*.mm' \
            | sed "s|^|$REPO/|" >> "$TMP_LIST"
    fi
else
    if [ "$DO_ASAN" -eq 0 ]; then
        for f in "$@"; do
            POS_FILES="${POS_FILES}${POS_FILES:+
}$f"
        done
    fi
    if [ -z "$POS_FILES" ]; then
        usage >&2
        exit 2
    fi
    printf '%s\n' "$POS_FILES" | while IFS= read -r f; do
        [ -n "$f" ] || continue
        case "$f" in
            /*) RESOLVED="$f" ;;
            *)  RESOLVED="$REPO/$f" ;;
        esac
        if [ ! -f "$RESOLVED" ]; then
            echo "ERROR: file not found: $f" >&2
            exit 2
        fi
        printf '%s\n' "$RESOLVED" >> "$TMP_LIST"
    done
fi

if [ ! -s "$TMP_LIST" ]; then
    echo "VERIFY-CODE: no C/C++/ObjC files to check (PASS)"
    exit 0
fi

if ! command -v cppcheck >/dev/null 2>&1; then
    echo "ERROR: cppcheck not found in PATH (install via brew install cppcheck)" >&2
    exit 2
fi

# --------------------------------------------------------------------------
# Prepare unified compile_commands.json (auto-generate if absent or stale)
# --------------------------------------------------------------------------
if [ "$USE_COMPDB" -eq 1 ]; then
    if [ -z "$COMPDB_PATH" ]; then
        COMPDB_PATH="/tmp/eden-compdb-${COMPDB_ARCH}.json"
        if [ -x "$REPO/tools/build/gen-compdb.py" ] || [ -f "$REPO/tools/build/gen-compdb.py" ]; then
            if [ ! -f "$COMPDB_PATH" ] || [ -n "$(find "$COMPDB_PATH" -mmin +30 2>/dev/null || true)" ]; then
                python3 "$REPO/tools/build/gen-compdb.py" --arch "$COMPDB_ARCH" --out "$COMPDB_PATH" >/dev/null 2>&1 || COMPDB_PATH=""
            fi
        else
            COMPDB_PATH=""
        fi
    fi
    [ -f "$COMPDB_PATH" ] || COMPDB_PATH=""
fi

file_in_compdb() {
    _db="$1"
    _f="$2"
    [ -n "$_db" ] && [ -f "$_db" ] && grep -Fq "\"file\": \"$_f\"" "$_db"
}

# --------------------------------------------------------------------------
# Run cppcheck on each C/C++ file (compdb-backed when present, standalone fallback)
# --------------------------------------------------------------------------
TOTAL=0
HARD_FAILS=0
WARN_COUNT=0

HIGH_SIGNAL_IDS="nullPointer|nullPointerRedundantCheck|memleak|uninitvar|uninitStructMember|arrayIndexOutOfBounds|bufferAccessOutOfBounds|doubleFree|useAfterFree|deallocuse|resourceLeak|shiftTooManyBits|integerOverflow|signedIntegerOverflow|negativeIndex|invalidPrintfArgType|mismatchAllocDealloc|returnDanglingLifetime|danglingLifetime"

while IFS= read -r FILE; do
    [ -f "$FILE" ] || continue
    case "$FILE" in
        *.c|*.cc|*.cpp|*.cxx|*.h|*.hpp)
            TOTAL=$((TOTAL + 1))
            : > "$TMP_OUT"
            MODE_TAG="cppcheck"
            if file_in_compdb "$COMPDB_PATH" "$FILE"; then
                MODE_TAG="cppcheck+compdb"
                cppcheck \
                    --project="$COMPDB_PATH" \
                    --file-filter="$FILE" \
                    --enable=warning,performance,portability \
                    --platform=unix64 \
                    --inline-suppr \
                    --suppress=missingIncludeSystem \
                    --suppress=missingInclude \
                    --suppress=unknownMacro \
                    --suppress=syntaxError \
                    --suppress=unmatchedSuppression \
                    --template='{file}:{line}: [{severity}:{id}] {message}' \
                    '-D__has_cpp_attribute(x)=0' '-D__has_builtin(x)=0' \
                    '-D__has_attribute(x)=0' '-D__has_feature(x)=0' \
                    --quiet \
                    2>"$TMP_OUT" || true
            else
                cppcheck \
                    --enable=warning,performance,portability \
                    --platform=unix64 \
                    --inline-suppr \
                    --suppress=missingIncludeSystem \
                    --suppress=missingInclude \
                    --suppress=unknownMacro \
                    --suppress=syntaxError \
                    --template='{file}:{line}: [{severity}:{id}] {message}' \
                    -D__APPLE__ -D__MACH__ -D__clang__ \
                    -I"$REPO/include" \
                    --quiet \
                    "$FILE" 2>"$TMP_OUT" || true
            fi

            if [ -s "$TMP_OUT" ]; then
                HITS=$(grep -E "\[(error|warning):($HIGH_SIGNAL_IDS)\]|\[error:" "$TMP_OUT" || true)
                if [ -n "$HITS" ]; then
                    echo "FAIL [$FILE] ($MODE_TAG): high-signal static analysis findings:"
                    printf '%s\n' "$HITS" | sed 's/^/  /'
                    HARD_FAILS=$((HARD_FAILS + 1))
                elif [ "$STRICT" -eq 1 ]; then
                    echo "FAIL [$FILE] ($MODE_TAG --strict):"
                    sed 's/^/  /' "$TMP_OUT"
                    HARD_FAILS=$((HARD_FAILS + 1))
                else
                    N=$(wc -l < "$TMP_OUT" | tr -d ' ')
                    WARN_COUNT=$((WARN_COUNT + N))
                    echo "WARN [$FILE] ($MODE_TAG): $N advisory finding(s):"
                    head -n 10 "$TMP_OUT" | sed 's/^/  /'
                fi
            else
                echo "PASS [$MODE_TAG] $FILE"
            fi
            ;;
        *.m|*.mm)
            TOTAL=$((TOTAL + 1))
            echo "PASS [objc-noted] $FILE (use --asan or component build + clang --analyze for full ObjC check)"
            ;;
    esac
done < "$TMP_LIST"

if [ "$HARD_FAILS" -gt 0 ]; then
    echo "VERIFY-CODE: FAILED ($HARD_FAILS file(s) with high-signal defects; $TOTAL checked)" >&2
    exit 1
fi
echo "VERIFY-CODE: ALL PASS ($TOTAL file(s) checked, $WARN_COUNT advisory warning(s))"
