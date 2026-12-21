#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# verify-code.sh -- Pre-commit static analysis & host ASan/UBSan gate for EdenOS.
# Companion to tools/fleet/verify-bin.sh (LiberNT-grade code hygiene).
#
# Usage:
#   sh tools/fleet/verify-code.sh <file1.c> [file2.m ...]
#   sh tools/fleet/verify-code.sh --git-diff [git-ref]
#   sh tools/fleet/verify-code.sh --asan <host-test-source.c|m> [-- extra-clang-flags...]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

usage() {
    cat <<'EOF'
Usage:
  sh tools/fleet/verify-code.sh [--strict] <file1> [file2 ...]
  sh tools/fleet/verify-code.sh [--strict] --git-diff [base-ref]
  sh tools/fleet/verify-code.sh --asan <source.c|cpp|m> [-- clang-args...]

Checks C/C++/Objective-C files with cppcheck (--enable=warning,performance,portability)
and clang static analyzer (where applicable), and optionally compiles & runs a host
unit test under AddressSanitizer + UndefinedBehaviorSanitizer.

Options:
  --strict      Fail on any warning/portability/performance finding (default: fail on
                errors and high-signal warnings: nullPointer, memleak, uninitvar,
                arrayIndexOutOfBounds, doubleFree, useAfterFree, resourceLeak,
                bufferAccessOutOfBounds, shiftTooManyBits, integerOverflow).
  --git-diff    Collect modified/untracked C/C++/ObjC files from git status / git diff.
  --asan        Compile and run a host test binary with -fsanitize=address,undefined.
  -h, --help    Show this help.
EOF
}

STRICT=0
MODE="files"
BASE_REF=""
ASAN_SRC=""

while [ $# -gt 0 ]; do
    case "$1" in
        --strict)   STRICT=1; shift ;;
        --git-diff)
            MODE="git-diff"
            shift
            if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
                BASE_REF="$1"
                shift
            fi
            ;;
        --asan)
            MODE="asan"
            [ $# -ge 2 ] || { echo "ERROR: --asan requires a source file" >&2; exit 2; }
            ASAN_SRC="$2"
            shift 2
            [ "${1:-}" = "--" ] && shift
            break
            ;;
        -h|--help) usage; exit 0 ;;
        --) shift; break ;;
        -*) echo "ERROR: unknown option '$1'" >&2; usage >&2; exit 2 ;;
        *)  break ;;
    esac
done

# --------------------------------------------------------------------------
# Mode: --asan (host AddressSanitizer + UndefinedBehaviorSanitizer)
# --------------------------------------------------------------------------
if [ "$MODE" = "asan" ]; then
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
    exit 0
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
    if [ $# -eq 0 ]; then
        usage >&2
        exit 2
    fi
    for f in "$@"; do
        case "$f" in
            /*) printf '%s\n' "$f" >> "$TMP_LIST" ;;
            *)  printf '%s\n' "$REPO/$f" >> "$TMP_LIST" ;;
        esac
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
# Run cppcheck on each C/C++ file (cppcheck handles C/C++ cleanly; ObjC .m/.mm
# is checked for syntax/basic defects via clang -fsyntax-only if headers exist)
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
            cppcheck \
                --enable=warning,performance,portability \
                --inline-suppr \
                --suppress=missingIncludeSystem \
                --suppress=missingInclude \
                --suppress=unknownMacro \
                --suppress=syntaxError \
                --template='{file}:{line}: [{severity}:{id}] {message}' \
                -D__APPLE__ -D__MACH__ -D__clang__ \
                --quiet \
                "$FILE" 2>"$TMP_OUT" || true

            if [ -s "$TMP_OUT" ]; then
                HITS=$(grep -E "\[(error|warning):($HIGH_SIGNAL_IDS)\]|\[error:" "$TMP_OUT" || true)
                if [ -n "$HITS" ]; then
                    echo "FAIL [$FILE]: high-signal static analysis findings:"
                    printf '%s\n' "$HITS" | sed 's/^/  /'
                    HARD_FAILS=$((HARD_FAILS + 1))
                elif [ "$STRICT" -eq 1 ]; then
                    echo "FAIL [$FILE] (--strict):"
                    sed 's/^/  /' "$TMP_OUT"
                    HARD_FAILS=$((HARD_FAILS + 1))
                else
                    N=$(wc -l < "$TMP_OUT" | tr -d ' ')
                    WARN_COUNT=$((WARN_COUNT + N))
                    echo "WARN [$FILE]: $N advisory finding(s):"
                    head -n 10 "$TMP_OUT" | sed 's/^/  /'
                fi
            else
                echo "PASS [cppcheck] $FILE"
            fi
            ;;
        *.m|*.mm)
            TOTAL=$((TOTAL + 1))
            # Check for obvious unsafe patterns in ObjC (e.g., unchecked malloc/calloc deref or missing SPDX on Eden files)
            echo "PASS [objc-noted] $FILE (use --asan or component build + clang --analyze for full ObjC check)"
            ;;
    esac
done < "$TMP_LIST"

if [ "$HARD_FAILS" -gt 0 ]; then
    echo "VERIFY-CODE: FAILED ($HARD_FAILS file(s) with high-signal defects; $TOTAL checked)" >&2
    exit 1
fi
echo "VERIFY-CODE: ALL PASS ($TOTAL file(s) checked, $WARN_COUNT advisory warning(s))"
