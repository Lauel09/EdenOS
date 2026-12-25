#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-TERMINFO-tic-fallback-gate.sh
# Tier 0 host-only gate (BUILD-AUDIT-515 review finding 2):
# Verifies BSD/share/terminfo/Makefile under a brew-less PATH=/usr/bin:/bin:
#   1. With restricted PATH=/usr/bin:/bin, `make -C BSD/share/terminfo install`
#      either compiles cleanly and passes `infocmp -x -A <dir> xterm-256color`
#      (when ncurses >= 6.1 is installed in a standard prefix) OR fails early
#      with a clear diagnostic naming the required ncurses tic and leaves no
#      partial ${SYSROOT_DIR}/usr/share/terminfo directory.
#   2. When explicitly pointed at an older system `/usr/bin/tic` (< 6.1), the
#      recipe fails early with a clear diagnostic naming the required ncurses
#      tic instead of dying mid-compile with a partial terminfo directory.
#
# Usage:
#   sh tools/tests/HB-TERMINFO-tic-fallback-gate.sh [--host-only] [--arch arm64|amd64|both]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "TERMINFO-tic-fallback" "$@"

TMP_BASE=$(mktemp -d "${TMPDIR:-/tmp}/ba515-terminfo.XXXXXX")
FAILS=0

cleanup() {
    _rc=$?
    rm -rf "$TMP_BASE"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

is_modern_ncurses() {
    _bin="$1"
    [ -x "$_bin" ] || return 1
    _ver=$("$_bin" -V 2>/dev/null || true)
    case "$_ver" in
        *"ncurses "*)
            _num=$(printf '%s\n' "$_ver" | sed -n 's/.*ncurses \([0-9][0-9]*\.[0-9][0-9]*\).*/\1/p')
            _maj=${_num%%.*}
            _min=${_num#*.}
            [ -n "$_maj" ] && [ -n "$_min" ] || return 1
            if [ "$_maj" -gt 6 ] || { [ "$_maj" -eq 6 ] && [ "$_min" -ge 1 ]; }; then
                return 0
            fi
            ;;
    esac
    return 1
}

# Dynamically probe whether the host has a modern ncurses (>= 6.1) anywhere,
# without assuming /opt/homebrew exists on every machine.
HOST_MODERN_INFOCMP=""
_brew_nc=""
if command -v brew >/dev/null 2>&1; then
    _brew_nc=$(brew --prefix ncurses 2>/dev/null || true)
fi
for _p in \
    ${_brew_nc:+"$_brew_nc"} \
    ${HOMEBREW_PREFIX:+"$HOMEBREW_PREFIX/opt/ncurses"} \
    /opt/homebrew/opt/ncurses \
    /usr/local/opt/ncurses \
    /usr/local \
    /usr
do
    [ -n "$_p" ] || continue
    if is_modern_ncurses "$_p/bin/tic" && [ -x "$_p/bin/infocmp" ]; then
        HOST_MODERN_INFOCMP="$_p/bin/infocmp"
        break
    fi
done

gate_info "Case 1: env PATH=/usr/bin:/bin make -C BSD/share/terminfo install"
SYS1="$TMP_BASE/sysroot-restricted"
LOG1="$TMP_BASE/make-restricted.log"
mkdir -p "$SYS1"
RC1=0
env -u HOMEBREW_PREFIX PATH=/usr/bin:/bin \
    make -C "$GATE_ROOT/BSD/share/terminfo" install SYSROOT_DIR="$SYS1" \
    >"$LOG1" 2>&1 || RC1=$?

if [ -n "$HOST_MODERN_INFOCMP" ]; then
    if [ "$RC1" -eq 0 ]; then
        echo "CHECK restricted_path_make_install: 1"
    else
        cat "$LOG1" >&2 || true
        echo "CHECK restricted_path_make_install: 0 (rc=$RC1)"
        FAILS=$((FAILS + 1))
    fi

    _ti_dir="$SYS1/usr/share/terminfo"
    _ic_out="$TMP_BASE/infocmp-xterm-256color.out"
    if [ -d "$_ti_dir" ] && "$HOST_MODERN_INFOCMP" -x -A "$_ti_dir" xterm-256color >"$_ic_out" 2>&1; then
        if grep -q 'xterm-256color' "$_ic_out" && ! grep -q '\\E\[22;0;0t' "$_ic_out"; then
            echo "CHECK restricted_path_infocmp_sanity: 1"
        else
            cat "$_ic_out" >&2 || true
            echo "CHECK restricted_path_infocmp_sanity: 0 (unexpected entry content)"
            FAILS=$((FAILS + 1))
        fi
    else
        cat "$_ic_out" >&2 || true
        echo "CHECK restricted_path_infocmp_sanity: 0"
        FAILS=$((FAILS + 1))
    fi
else
    # Truly brew-less host with no modern ncurses: must fail early cleanly
    # without leaving a partial terminfo directory.
    if [ "$RC1" -ne 0 ] && grep -qi 'ncurses tic >= 6\.1' "$LOG1" && ! grep -q 'error writing' "$LOG1" && [ ! -e "$SYS1/usr/share/terminfo" ]; then
        echo "CHECK restricted_path_early_fail_clean: 1"
    else
        cat "$LOG1" >&2 || true
        echo "CHECK restricted_path_early_fail_clean: 0 (rc=$RC1)"
        FAILS=$((FAILS + 1))
    fi
fi

# Case 2: explicitly force old system /usr/bin/tic when it is < 6.1
if [ -x /usr/bin/tic ] && ! is_modern_ncurses /usr/bin/tic; then
    gate_info "Case 2: forced old /usr/bin/tic must fail early with clear diagnostic and no partial dir"
    SYS2="$TMP_BASE/sysroot-oldtic"
    LOG2="$TMP_BASE/make-oldtic.log"
    mkdir -p "$SYS2"
    RC2=0
    env -u HOMEBREW_PREFIX PATH=/usr/bin:/bin \
        make -C "$GATE_ROOT/BSD/share/terminfo" install \
        SYSROOT_DIR="$SYS2" TIC=/usr/bin/tic INFOCMP=/usr/bin/infocmp \
        >"$LOG2" 2>&1 || RC2=$?

    if [ "$RC2" -ne 0 ] && grep -qi 'ncurses tic >= 6\.1' "$LOG2" && ! grep -q 'error writing' "$LOG2"; then
        echo "CHECK old_tic_clear_early_diagnostic: 1"
    else
        cat "$LOG2" >&2 || true
        echo "CHECK old_tic_clear_early_diagnostic: 0 (rc=$RC2)"
        FAILS=$((FAILS + 1))
    fi

    if [ ! -e "$SYS2/usr/share/terminfo" ]; then
        echo "CHECK old_tic_no_partial_terminfo: 1"
    else
        echo "CHECK old_tic_no_partial_terminfo: 0 (partial dir left behind)"
        FAILS=$((FAILS + 1))
    fi
fi

# Case 3: verify bmake compatibility when bmake is available
if command -v bmake >/dev/null 2>&1 && [ -n "$HOST_MODERN_INFOCMP" ]; then
    gate_info "Case 3: bmake compatibility under restricted PATH"
    BMAKE_BIN=$(command -v bmake)
    SYS3="$TMP_BASE/sysroot-bmake"
    LOG3="$TMP_BASE/bmake-restricted.log"
    mkdir -p "$SYS3"
    RC3=0
    env -u HOMEBREW_PREFIX PATH=/usr/bin:/bin \
        "$BMAKE_BIN" -C "$GATE_ROOT/BSD/share/terminfo" install SYSROOT_DIR="$SYS3" \
        >"$LOG3" 2>&1 || RC3=$?
    if [ "$RC3" -eq 0 ] && "$HOST_MODERN_INFOCMP" -x -A "$SYS3/usr/share/terminfo" xterm-256color >/dev/null 2>&1; then
        echo "CHECK bmake_restricted_path_install: 1"
    else
        cat "$LOG3" >&2 || true
        echo "CHECK bmake_restricted_path_install: 0 (rc=$RC3)"
        FAILS=$((FAILS + 1))
    fi
fi

echo "CHECK fails: $FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "HB-TERMINFO-TIC-FALLBACK-GATE-FAIL fails=$FAILS" >&2
    exit 1
fi
echo "HB-TERMINFO-TIC-FALLBACK-GATE-PASS fails=0"
exit 0
