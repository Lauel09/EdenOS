#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Shared Denim compiler selection for every EdenOS tool.
#
# eden_denim_select sets EDEN_DENIM_BIN and EDEN_DENIM_VERSION. DENIM (if set)
# wins over PATH, then the source-tree and local-install fallbacks. A compiler
# older than EDEN_DENIM_MIN_VERSION is refused with a clear message. When this
# file is run instead of sourced, it prints the selected compiler path.

EDEN_DENIM_MIN_VERSION=0.2.62

_eden_denim_fail() {
    printf 'eden-denim: %s\n' "$*" >&2
    return 1
}

_eden_denim_version_ok() {
    _dd_ver=$1
    _dd_major=${_dd_ver%%.*}
    _dd_rest=${_dd_ver#*.}
    _dd_minor=${_dd_rest%%.*}
    _dd_patch=${_dd_rest#*.}
    case "$_dd_major" in ''|*[!0-9]*) return 1 ;; esac
    case "$_dd_minor" in ''|*[!0-9]*) return 1 ;; esac
    case "$_dd_patch" in ''|*[!0-9]*) return 1 ;; esac
    [ "$_dd_major" -gt 0 ] && return 0
    [ "$_dd_minor" -gt 2 ] && return 0
    [ "$_dd_minor" -lt 2 ] && return 1
    [ "$_dd_patch" -ge 62 ]
}

eden_denim_select() {
    _dd_bin=
    if [ -n "${DENIM:-}" ]; then
        [ -x "$DENIM" ] || {
            _eden_denim_fail "DENIM is not executable: $DENIM"
            return 1
        }
        _dd_bin=$DENIM
    else
        _dd_path=$(command -v denim 2>/dev/null || true)
        if [ -n "$_dd_path" ] && [ -x "$_dd_path" ]; then
            _dd_bin=$_dd_path
        elif [ -x "$HOME/denim/lang/target/release/denim" ]; then
            _dd_bin=$HOME/denim/lang/target/release/denim
        elif [ -x "$HOME/.local/bin/denim" ]; then
            _dd_bin=$HOME/.local/bin/denim
        fi
    fi
    [ -n "$_dd_bin" ] || {
        _eden_denim_fail "denim compiler not found; install Denim $EDEN_DENIM_MIN_VERSION or newer or set DENIM"
        return 1
    }

    _dd_out=$("$_dd_bin" --version 2>&1) || {
        _eden_denim_fail "cannot run $_dd_bin --version"
        return 1
    }
    _dd_ver=$(printf '%s\n' "$_dd_out" | awk '$1 == "denim" { print $2; exit }')
    if [ -z "$_dd_ver" ]; then
        _eden_denim_fail "cannot read Denim version from $_dd_bin --version"
        return 1
    fi
    if ! _eden_denim_version_ok "$_dd_ver"; then
        _eden_denim_fail "$_dd_bin is Denim $_dd_ver; version $EDEN_DENIM_MIN_VERSION or newer is required"
        return 1
    fi

    EDEN_DENIM_BIN=$_dd_bin
    EDEN_DENIM_VERSION=$_dd_ver
    export EDEN_DENIM_BIN EDEN_DENIM_VERSION
}

if [ "${0##*/}" = "denim.sh" ]; then
    eden_denim_select || exit 1
    printf '%s\n' "$EDEN_DENIM_BIN"
fi
