#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Shared QEMU and UEFI firmware selection for every EdenOS tool.
#
# eden_qemu_select <arm64|amd64> [--firmware] sets EDEN_QEMU_BIN,
# EDEN_QEMU_FW, EDEN_QEMU_FW_VARS and EDEN_QEMU_VERSION. The EDEN_QEMU_*
# variable wins over PATH; the firmware environment override wins over the
# firmware next to the chosen QEMU. Without --firmware, missing firmware is
# not an error and EDEN_QEMU_FW is empty.

_eden_qemu_fw_in_dir() {
    _eq_if_dir="$1"
    for _eq_if_name in $_eq_fw_names; do
        if [ -r "$_eq_if_dir/$_eq_if_name" ]; then
            _eq_found_fw="$(CDPATH= cd -- "$_eq_if_dir" && pwd -P)/$_eq_if_name"
            return 0
        fi
    done
    return 1
}

eden_qemu_select() {
    _eq_arch="$1"
    _eq_require_fw=0
    shift || true
    case "${1:-}" in
        --firmware) _eq_require_fw=1 ;;
        "") ;;
        *)
            printf 'eden-qemu: unknown option %s\n' "$1" >&2
            exit 1
            ;;
    esac

    case "$_eq_arch" in
        arm64|aarch64)
            _eq_arch=arm64
            _eq_bin_name=qemu-system-aarch64
            _eq_fw_name=edk2-aarch64-code.fd
            _eq_fw_names="edk2-aarch64-code.fd edk2-arm-code.fd QEMU_EFI.fd"
            _eq_fw_vars_names="edk2-aarch64-vars.fd"
            _eq_bin="${EDEN_QEMU_ARM64:-${QEMU_AARCH64:-}}"
            _eq_fw="${EDEN_FW_ARM64:-${LADDER_FW_ARM64:-${LADDER_FW:-}}}"
            _eq_fw_vars="${EDEN_FW_VARS_ARM64:-}"
            ;;
        amd64|x86_64)
            _eq_arch=amd64
            _eq_bin_name=qemu-system-x86_64
            _eq_fw_name=edk2-x86_64-code.fd
            _eq_fw_names="edk2-x86_64-code.fd OVMF_CODE.fd OVMF_CODE_4M.fd OVMF.fd"
            _eq_fw_vars_names="edk2-i386-vars.fd"
            _eq_bin="${EDEN_QEMU_AMD64:-${QEMU_X86_64:-${QEMU_AMD64:-}}}"
            _eq_fw="${EDEN_FW_AMD64:-${LADDER_FW_AMD64:-${OVMF_CODE:-}}}"
            _eq_fw_vars="${EDEN_FW_VARS_AMD64:-${OVMF_VARS:-}}"
            ;;
        *)
            printf 'eden-qemu: invalid architecture %s (expected arm64 or amd64)\n' "$_eq_arch" >&2
            exit 1
            ;;
    esac

    if [ -z "$_eq_bin" ]; then
        _eq_bin=$(command -v "$_eq_bin_name" 2>/dev/null || true)
    fi
    if [ -z "$_eq_bin" ] && [ -n "${HOMEBREW_PREFIX:-}" ] &&
       [ -x "$HOMEBREW_PREFIX/bin/$_eq_bin_name" ]; then
        _eq_bin="$HOMEBREW_PREFIX/bin/$_eq_bin_name"
    fi
    [ -n "$_eq_bin" ] || {
        printf 'eden-qemu: %s not found; set EDEN_QEMU_%s to its path or add it to PATH\n' \
            "$_eq_bin_name" "$(printf '%s' "$_eq_arch" | tr 'a-z' 'A-Z')" >&2
        exit 1
    }
    [ -x "$_eq_bin" ] || {
        printf 'eden-qemu: QEMU is not executable: %s\n' "$_eq_bin" >&2
        exit 1
    }

    _eq_version=
    _eq_vtmp=$(mktemp "${TMPDIR:-/tmp}/eden-qemu-ver.XXXXXX" 2>/dev/null || true)
    if [ -n "$_eq_vtmp" ]; then
        "$_eq_bin" --version >"$_eq_vtmp" 2>/dev/null &
        _eq_vpid=$!
        ( sleep 2; kill "$_eq_vpid" 2>/dev/null || true; sleep 1; kill -KILL "$_eq_vpid" 2>/dev/null || true ) &
        _eq_vwatch=$!
        wait "$_eq_vpid" 2>/dev/null || true
        kill "$_eq_vwatch" 2>/dev/null || true
        wait "$_eq_vwatch" 2>/dev/null || true
        _eq_version=$(sed -n '1s/.*version \([^ ]*\).*/\1/p' "$_eq_vtmp" | head -n 1)
        rm -f "$_eq_vtmp"
    fi
    [ -n "$_eq_version" ] || _eq_version=unknown

    _eq_fw_explicit=0
    [ -n "$_eq_fw" ] && _eq_fw_explicit=1
    if [ -z "$_eq_fw" ] && [ -n "${QEMU_FW_DIR:-}" ]; then
        if _eden_qemu_fw_in_dir "$QEMU_FW_DIR"; then
            _eq_fw=$_eq_found_fw
            _eq_fw_explicit=1
        fi
    fi
    if [ -n "$_eq_fw" ]; then
        if [ ! -r "$_eq_fw" ]; then
            if [ "$_eq_require_fw" = 1 ]; then
                printf 'eden-qemu: firmware not readable: %s\n' "$_eq_fw" >&2
                exit 1
            fi
            _eq_fw=""
        fi
    fi
    if [ -z "$_eq_fw" ] && [ "$_eq_fw_explicit" = 0 ]; then
        _eq_qdir=$(dirname -- "$_eq_bin")
        if _eden_qemu_fw_in_dir "$_eq_qdir/../share/qemu"; then
            _eq_fw=$_eq_found_fw
        fi
        if [ -z "$_eq_fw" ]; then
            _eq_old_ifs=$IFS
            IFS=:
            for _eq_pdir in $PATH; do
                [ -n "$_eq_pdir" ] || continue
                if _eden_qemu_fw_in_dir "$_eq_pdir/../share/qemu"; then
                    _eq_fw=$_eq_found_fw
                    break
                fi
            done
            IFS=$_eq_old_ifs
        fi
        if [ -z "$_eq_fw" ]; then
            _eq_brew="${HOMEBREW_PREFIX:-}"
            if [ -z "$_eq_brew" ] && command -v brew >/dev/null 2>&1; then
                _eq_brew=$(brew --prefix 2>/dev/null || true)
            fi
            for _eq_dir in ${_eq_brew:+"$_eq_brew/share/qemu"} \
                /usr/local/share/qemu /usr/share/qemu \
                /usr/share/OVMF /usr/share/ovmf /usr/share/edk2/ovmf \
                /usr/share/edk2/aarch64 /usr/share/edk2/arm /usr/share/AAVMF; do
                if _eden_qemu_fw_in_dir "$_eq_dir"; then
                    _eq_fw=$_eq_found_fw
                    break
                fi
            done
        fi
    fi
    if [ -z "$_eq_fw" ] && [ "$_eq_require_fw" = 1 ]; then
        printf 'eden-qemu: firmware not found: %s (set EDEN_FW_%s)\n' \
            "$_eq_fw_name" "$(printf '%s' "$_eq_arch" | tr 'a-z' 'A-Z')" >&2
        exit 1
    fi

    if [ -z "$_eq_fw_vars" ] && [ -n "$_eq_fw" ]; then
        _eq_fw_dir=$(dirname -- "$_eq_fw")
        _eq_fw_base=$(basename -- "$_eq_fw")
        case "$_eq_fw_base" in
            *CODE*)
                _eq_vname=$(printf '%s' "$_eq_fw_base" | sed 's/CODE/VARS/')
                if [ -r "$_eq_fw_dir/$_eq_vname" ]; then
                    _eq_fw_vars="$_eq_fw_dir/$_eq_vname"
                fi
                ;;
        esac
        if [ -z "$_eq_fw_vars" ]; then
            for _eq_vname in $_eq_fw_vars_names; do
                if [ -r "$_eq_fw_dir/$_eq_vname" ]; then
                    _eq_fw_vars="$_eq_fw_dir/$_eq_vname"
                    break
                fi
            done
        fi
    fi

    _eq_qdir=$(dirname -- "$_eq_bin")
    if [ "${PATH%%:*}" != "$_eq_qdir" ]; then
        PATH="$_eq_qdir:$PATH"
        export PATH
    fi

    case "$_eq_arch" in
        arm64)
            if [ -z "${_EDEN_QEMU_PRINTED_ARM64:-}" ]; then
                printf 'eden-qemu: %s %s (%s)\n' "$_eq_bin_name" "$_eq_bin" "$_eq_version" >&2
                _EDEN_QEMU_PRINTED_ARM64=1
                export _EDEN_QEMU_PRINTED_ARM64
            fi
            ;;
        amd64)
            if [ -z "${_EDEN_QEMU_PRINTED_AMD64:-}" ]; then
                printf 'eden-qemu: %s %s (%s)\n' "$_eq_bin_name" "$_eq_bin" "$_eq_version" >&2
                _EDEN_QEMU_PRINTED_AMD64=1
                export _EDEN_QEMU_PRINTED_AMD64
            fi
            ;;
    esac

    EDEN_QEMU_BIN=$_eq_bin
    EDEN_QEMU_FW=$_eq_fw
    EDEN_QEMU_FW_VARS=$_eq_fw_vars
    EDEN_QEMU_VERSION=$_eq_version
    export EDEN_QEMU_BIN EDEN_QEMU_FW EDEN_QEMU_FW_VARS EDEN_QEMU_VERSION
}
