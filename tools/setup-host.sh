#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Host environment bootstrapper and prerequisite checker for EdenOS.
#
# Supports macOS (Homebrew + Command Line Tools) and Linux (apt/dnf + official
# Swift.org toolchain for Darwin Mach-O Swift cross-compilation).
#
# Usage:
#   tools/setup-host.sh --check              verify all host build prerequisites
#   tools/setup-host.sh --install            install missing prerequisites
#   tools/setup-host.sh --install --no-swift skip Swift toolchain install on Linux
#   tools/setup-host.sh -h | --help

set -eu

MODE=check
INSTALL_SWIFT=1
SWIFT_VERSION="${EDEN_SWIFT_VERSION:-6.1}"

usage() {
    sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case "$1" in
        --check)    MODE=check ;;
        --install)  MODE=install ;;
        --no-swift) INSTALL_SWIFT=0 ;;
        --swift-version)
            [ $# -ge 2 ] || { usage >&2; exit 2; }
            SWIFT_VERSION="$2"
            shift
            ;;
        --swift-version=*)
            SWIFT_VERSION="${1#--swift-version=}"
            ;;
        -h|--help)  usage; exit 0 ;;
        *) echo "setup-host: unknown option: $1 (try --help)" >&2; exit 2 ;;
    esac
    shift
done

OS=$(uname -s)
HOST_ARCH=$(uname -m)

# Ensure Homebrew and Swiftly/Swift paths are discoverable when present.
for _p in /opt/homebrew/bin /usr/local/bin "$HOME/.local/share/swiftly/bin" /usr/share/swift/usr/bin /opt/swift/usr/bin; do
    [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$_p:$PATH" ;; esac
done
export PATH

have() { command -v "$1" >/dev/null 2>&1; }

install_macos() {
    if ! xcode-select -p >/dev/null 2>&1; then
        echo "error: Xcode Command Line Tools are not installed. Run: xcode-select --install" >&2
        exit 1
    fi
    if ! have brew; then
        echo "error: Homebrew not found. Install from https://brew.sh and re-run." >&2
        exit 1
    fi
    echo "==> setup-host [macOS]: installing Homebrew prerequisites"
    HOMEBREW_NO_AUTO_UPDATE=1 brew install \
        bmake cmake ninja ccache make bison flex openssl@3 libxml2 zlib zstd xz pkg-config qemu
}

install_linux_swift() {
    if have swiftc; then
        echo "==> setup-host [Linux]: swiftc already present: $(swiftc --version | head -n1)"
        return 0
    fi
    echo "==> setup-host [Linux]: installing official Swift.org toolchain ($SWIFT_VERSION) via swiftly"
    if ! have curl; then
        echo "error: curl is required to install Swift" >&2
        exit 1
    fi
    _arch_tag=$HOST_ARCH
    case "$_arch_tag" in
        arm64) _arch_tag=aarch64 ;;
        amd64) _arch_tag=x86_64 ;;
    esac
    _tmp=$(mktemp -d)
    trap 'rm -rf "$_tmp"' EXIT
    curl -fL "https://download.swift.org/swiftly/linux/swiftly-${_arch_tag}.tar.gz" -o "$_tmp/swiftly.tar.gz"
    tar -xzf "$_tmp/swiftly.tar.gz" -C "$_tmp"
    "$_tmp/swiftly" init --quiet-shell-followup -y --no-modify-profile
    PATH="$HOME/.local/share/swiftly/bin:$PATH"
    export PATH
    swiftly install "$SWIFT_VERSION"
    swiftly use "$SWIFT_VERSION"
}

install_linux() {
    if have apt-get; then
        echo "==> setup-host [Linux/apt]: installing build prerequisites"
        sudo apt-get update -qq
        sudo apt-get install -y -qq \
            bmake cmake ninja-build ccache make bison flex clang lld \
            libssl-dev libxml2-dev zlib1g-dev uuid-dev libarchive-dev \
            libbz2-dev liblzma-dev libacl1-dev libbsd-dev libmd-dev \
            libblocksruntime-dev libpng-dev pkg-config python3 zstd xz-utils curl \
            qemu-system-arm qemu-system-x86
    elif have dnf; then
        echo "==> setup-host [Linux/dnf]: installing build prerequisites"
        sudo dnf install -y \
            bmake cmake ninja-build ccache make bison flex clang lld \
            openssl-devel libxml2-devel zlib-devel libuuid-devel libarchive-devel \
            bzip2-devel xz-devel libacl-devel libbsd-devel libmd-devel \
            libpng-devel pkgconf-pkg-config python3 zstd xz curl \
            qemu-system-aarch64 qemu-system-x86
    else
        echo "error: unsupported Linux package manager (need apt-get or dnf)" >&2
        exit 1
    fi
    if [ "$INSTALL_SWIFT" = 1 ]; then
        install_linux_swift
    fi
}

check_host() {
    missing=0
    warnings=0

    check_cmd() {
        _label=$1
        shift
        for _c in "$@"; do
            if have "$_c"; then
                printf "  [OK]   %-16s (%s)\n" "$_label" "$(command -v "$_c")"
                return 0
            fi
        done
        printf "  [MISS] %-16s (tried: %s)\n" "$_label" "$*"
        missing=$((missing + 1))
        return 1
    }

    check_opt() {
        _label=$1
        shift
        for _c in "$@"; do
            if have "$_c"; then
                printf "  [OK]   %-16s (%s)\n" "$_label" "$(command -v "$_c")"
                return 0
            fi
        done
        printf "  [WARN] %-16s (optional; tried: %s)\n" "$_label" "$*"
        warnings=$((warnings + 1))
        return 0
    }

    echo "==> setup-host: checking $OS ($HOST_ARCH) prerequisites"
    check_cmd clang clang
    check_cmd clang++ clang++
    check_cmd cmake cmake
    check_cmd ninja ninja
    check_cmd bmake bmake
    check_cmd gmake gmake make
    check_cmd bison bison
    check_cmd flex flex
    check_cmd python3 python3
    check_cmd zstd zstd
    check_cmd curl curl
    if [ "$INSTALL_SWIFT" = 1 ]; then
        check_cmd swiftc swiftc
    else
        check_opt swiftc swiftc
    fi
    check_opt ccache ccache
    check_opt xz xz
    check_opt qemu-aarch64 qemu-system-aarch64
    check_opt qemu-x86_64 qemu-system-x86_64

    if [ "$OS" = Linux ]; then
        check_cmd lld ld.lld lld
        check_cmd sha256sum sha256sum shasum
    elif [ "$OS" = Darwin ]; then
        if xcode-select -p >/dev/null 2>&1; then
            printf "  [OK]   %-16s (%s)\n" "CommandLineTools" "$(xcode-select -p)"
        else
            printf "  [MISS] %-16s (run: xcode-select --install)\n" "CommandLineTools"
            missing=$((missing + 1))
        fi
    fi

    # Version checks (cmake >= 3.24)
    if have cmake; then
        _cm_ver=$(cmake --version | head -n1 | sed -E 's/^cmake version ([0-9]+\.[0-9]+).*/\1/')
        _cm_maj=${_cm_ver%%.*}
        _cm_min=${_cm_ver#*.}
        if [ "${_cm_maj:-0}" -lt 3 ] || { [ "${_cm_maj:-0}" -eq 3 ] && [ "${_cm_min:-0}" -lt 24 ]; }; then
            printf "  [MISS] %-16s (need >= 3.24, found %s)\n" "cmake-version" "$_cm_ver"
            missing=$((missing + 1))
        fi
    fi

    echo "==> setup-host: missing=$missing warnings=$warnings"
    if [ "$missing" -ne 0 ]; then
        echo "Run: tools/setup-host.sh --install" >&2
        exit 1
    fi
}

case "$MODE" in
    install)
        case "$OS" in
            Darwin) install_macos ;;
            Linux)  install_linux ;;
            *) echo "error: unsupported host OS: $OS" >&2; exit 1 ;;
        esac
        check_host
        ;;
    check)
        check_host
        ;;
esac
