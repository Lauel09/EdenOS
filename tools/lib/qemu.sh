#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Shared QEMU and UEFI firmware selection for every EdenOS tool.
#
# eden_qemu_select <arm64|amd64> sets EDEN_QEMU_BIN, EDEN_QEMU_FW and
# EDEN_QEMU_VERSION. The EDEN_QEMU_* variable wins over PATH; the firmware
# environment override wins over the firmware next to the chosen QEMU.

eden_qemu_select() {
    _eq_arch="$1"
    case "$_eq_arch" in
        arm64|aarch64)
            _eq_arch=arm64
            _eq_bin_name=qemu-system-aarch64
            _eq_fw_name=edk2-aarch64-code.fd
            _eq_fw_vars_name=edk2-aarch64-vars.fd
            _eq_bin="${EDEN_QEMU_ARM64:-${QEMU_AARCH64:-}}"
            _eq_fw="${EDEN_FW_ARM64:-${LADDER_FW_ARM64:-${LADDER_FW:-}}}"
            _eq_fw_vars="${EDEN_FW_VARS_ARM64:-}"
            ;;
        amd64|x86_64)
            _eq_arch=amd64
            _eq_bin_name=qemu-system-x86_64
            _eq_fw_name=edk2-x86_64-code.fd
            _eq_fw_vars_name=edk2-i386-vars.fd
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
    [ -n "$_eq_bin" ] || {
        printf 'eden-qemu: %s not found; set EDEN_QEMU_%s to its path or add it to PATH\n' \
            "$_eq_bin_name" "$(printf '%s' "$_eq_arch" | tr 'a-z' 'A-Z')" >&2
        exit 1
    }
    [ -x "$_eq_bin" ] || {
        printf 'eden-qemu: QEMU is not executable: %s\n' "$_eq_bin" >&2
        exit 1
    }

    _eq_version=$("$_eq_bin" --version 2>/dev/null | sed -n '1s/.*version \([^ ]*\).*/\1/p')
    [ -n "$_eq_version" ] || _eq_version=unknown

    if [ -z "$_eq_fw" ] && [ -n "${QEMU_FW_DIR:-}" ]; then
        _eq_fw="$QEMU_FW_DIR/$_eq_fw_name"
    fi
    if [ -n "$_eq_fw" ]; then
        [ -r "$_eq_fw" ] || {
            printf 'eden-qemu: firmware not readable: %s\n' "$_eq_fw" >&2
            exit 1
        }
    else
        _eq_qdir=$(dirname -- "$_eq_bin")
        for _eq_dir in "$_eq_qdir/../share/qemu"; do
            if [ -r "$_eq_dir/$_eq_fw_name" ]; then
                _eq_fw="$(CDPATH= cd -- "$_eq_dir" && pwd -P)/$_eq_fw_name"
                break
            fi
        done
        if [ -z "$_eq_fw" ]; then
            _eq_old_ifs=$IFS
            IFS=:
            for _eq_pdir in $PATH; do
                [ -n "$_eq_pdir" ] || continue
                if [ -r "$_eq_pdir/../share/qemu/$_eq_fw_name" ]; then
                    _eq_fw="$(CDPATH= cd -- "$_eq_pdir/../share/qemu" && pwd -P)/$_eq_fw_name"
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
                /usr/share/edk2/aarch64 /usr/share/edk2/ovmf /usr/share/OVMF /usr/share/AAVMF; do
                if [ -r "$_eq_dir/$_eq_fw_name" ]; then
                    _eq_fw="$(CDPATH= cd -- "$_eq_dir" && pwd -P)/$_eq_fw_name"
                    break
                fi
            done
        fi
        [ -n "$_eq_fw" ] || {
            printf 'eden-qemu: firmware not found: %s (set EDEN_FW_%s)\n' \
                "$_eq_fw_name" "$(printf '%s' "$_eq_arch" | tr 'a-z' 'A-Z')" >&2
            exit 1
        }
    fi

    if [ -z "$_eq_fw_vars" ]; then
        _eq_fw_dir=$(dirname -- "$_eq_fw")
        if [ -r "$_eq_fw_dir/$_eq_fw_vars_name" ]; then
            _eq_fw_vars="$_eq_fw_dir/$_eq_fw_vars_name"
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
