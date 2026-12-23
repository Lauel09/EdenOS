#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Shared host-neutral toolchain environment for EdenOS tools/build-*.sh scripts.
#
# Resolves target compilers, linkers, and binutils strictly from EdenOS's own
# Default.xctoolchain (with optional ccache) and resolves host clang / swiftc
# cleanly on both macOS and Linux — never requiring Apple xcrun or hardcoded
# /Library/Developer/CommandLineTools paths on Linux.
#
# Usage (source after setting EDEN_ROOT or ROOT, BUILD_ROOT, and ARCH):
#   . "$ROOT/tools/lib/toolchain-env.sh"
#   eden_toolchain_init "$ARCH"   # ARCH = arm64 | amd64 | x86_64

eden_host_os() {
    uname -s
}

eden_host_nproc() {
    if command -v nproc >/dev/null 2>&1; then
        nproc
    elif command -v sysctl >/dev/null 2>&1; then
        sysctl -n hw.ncpu 2>/dev/null || echo 4
    else
        echo 4
    fi
}

eden_sha256_file() {
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | cut -d' ' -f1
    else
        sha256sum "$1" | cut -d' ' -f1
    fi
}

eden_find_host_clang() {
    if [ -n "${EDEN_HOST_CC:-}" ] && [ -x "$EDEN_HOST_CC" ]; then
        printf '%s\n' "$EDEN_HOST_CC"
    elif command -v clang >/dev/null 2>&1; then
        command -v clang
    elif [ -x /usr/bin/clang ]; then
        printf '%s\n' /usr/bin/clang
    else
        echo "error: toolchain-env: host clang not found in PATH" >&2
        return 1
    fi
}

eden_find_host_clangxx() {
    if [ -n "${EDEN_HOST_CXX:-}" ] && [ -x "$EDEN_HOST_CXX" ]; then
        printf '%s\n' "$EDEN_HOST_CXX"
    elif command -v clang++ >/dev/null 2>&1; then
        command -v clang++
    elif [ -x /usr/bin/clang++ ]; then
        printf '%s\n' /usr/bin/clang++
    else
        echo "error: toolchain-env: host clang++ not found in PATH" >&2
        return 1
    fi
}

eden_find_swiftc() {
    if [ -n "${SWIFTC:-}" ] && [ -x "$SWIFTC" ]; then
        printf '%s\n' "$SWIFTC"
        return 0
    fi
    for _p in \
        "$HOME/.local/share/swiftly/bin/swiftc" \
        /usr/share/swift/usr/bin/swiftc \
        /opt/swift/usr/bin/swiftc; do
        if [ -x "$_p" ]; then
            printf '%s\n' "$_p"
            return 0
        fi
    done
    if command -v swiftc >/dev/null 2>&1; then
        command -v swiftc
        return 0
    fi
    if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1; then
        xcrun --find swiftc 2>/dev/null && return 0
    fi
    echo "error: toolchain-env: swiftc not found (run tools/setup-host.sh --install)" >&2
    return 1
}

eden_find_sdk() {
    if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "$EDEN_SDKROOT" ] && [ "$(uname -s)" != Darwin ]; then
        printf '%s\n' "$EDEN_SDKROOT"
        return 0
    fi
    if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1; then
        _mac_sdk=$(xcrun --show-sdk-path 2>/dev/null || true)
        if [ -n "$_mac_sdk" ] && [ -d "$_mac_sdk" ]; then
            printf '%s\n' "$_mac_sdk"
            return 0
        fi
    fi
    if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "$EDEN_SDKROOT" ]; then
        printf '%s\n' "$EDEN_SDKROOT"
        return 0
    fi
    _broot="${BUILD_ROOT:-${EDEN_BUILD_DIR:-}}"
    for _cand in \
        "$_broot/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
        "$_broot/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"; do
        if [ -n "$_broot" ] && [ -d "$_cand" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
    done
    echo "error: toolchain-env: no SDK found (set EDEN_SDKROOT or build Developer stage)" >&2
    return 1
}

eden_find_tool() {
    _tool=$1
    if [ -n "${EDEN_TOOLCHAIN:-}" ] && [ -x "$EDEN_TOOLCHAIN/usr/bin/$_tool" ]; then
        printf '%s\n' "$EDEN_TOOLCHAIN/usr/bin/$_tool"
        return 0
    fi
    if command -v "$_tool" >/dev/null 2>&1; then
        command -v "$_tool"
        return 0
    fi
    if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1; then
        xcrun --find "$_tool" 2>/dev/null && return 0
    fi
    return 1
}

eden_toolchain_init() {
    _arch="${1:-arm64}"
    case "$_arch" in
        arm64|aarch64)
            EDEN_ARCH=arm64
            EDEN_CLANG_ARCH=arm64
            EDEN_TRIPLE=arm64-apple-macos15.0
            EDEN_DARWIN_TRIPLE=aarch64-apple-darwin
            ;;
        amd64|x86_64)
            EDEN_ARCH=amd64
            EDEN_CLANG_ARCH=x86_64
            EDEN_TRIPLE=x86_64-apple-macos15.0
            EDEN_DARWIN_TRIPLE=x86_64-apple-darwin
            ;;
        *)
            echo "error: toolchain-env: unsupported arch '$_arch'" >&2
            return 2
            ;;
    esac

    _root="${EDEN_ROOT:-${ROOT:-}}"
    if [ -z "${BUILD_ROOT:-}" ]; then
        if [ -n "${EDEN_BUILD_DIR:-}" ]; then
            BUILD_ROOT="$EDEN_BUILD_DIR"
        elif [ -n "$_root" ]; then
            BUILD_ROOT="$(CDPATH= cd -- "$_root/.." && pwd -P)/build"
        else
            echo "error: toolchain-env: set BUILD_ROOT or ROOT before calling eden_toolchain_init" >&2
            return 2
        fi
    fi

    EDEN_TOOLCHAIN="${EDEN_TOOLCHAIN:-$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}"
    EDEN_SYSROOT="${EDEN_SYSROOT:-$BUILD_ROOT/sysroot-$EDEN_ARCH}"
    if [ -z "${EDEN_SDKROOT:-}" ]; then
        if [ "$EDEN_ARCH" = arm64 ]; then
            EDEN_SDKROOT="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        else
            EDEN_SDKROOT="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
        fi
    fi

    # Target tools come strictly from EdenOS's own Default.xctoolchain.
    EDEN_CC="$EDEN_TOOLCHAIN/usr/bin/clang"
    EDEN_CXX="$EDEN_TOOLCHAIN/usr/bin/clang++"
    EDEN_AR="$EDEN_TOOLCHAIN/usr/bin/ar"
    EDEN_RANLIB="$EDEN_TOOLCHAIN/usr/bin/ranlib"
    EDEN_NM="$EDEN_TOOLCHAIN/usr/bin/nm"
    EDEN_STRIP="$EDEN_TOOLCHAIN/usr/bin/strip"
    EDEN_LIPO="$EDEN_TOOLCHAIN/usr/bin/lipo"
    EDEN_LIBTOOL="$EDEN_TOOLCHAIN/usr/bin/libtool"
    EDEN_LD="$EDEN_TOOLCHAIN/usr/bin/ld64"
    EDEN_INSTALL_NAME_TOOL="$EDEN_TOOLCHAIN/usr/bin/install_name_tool"
    EDEN_OTOOL="$EDEN_TOOLCHAIN/usr/bin/otool"

    # Host compilers for build-time code generators (host-neutral).
    HOST_CC=$(eden_find_host_clang)
    HOST_CXX=$(eden_find_host_clangxx)

    # Optional ccache (shared across worktrees).
    EDEN_CCACHE=
    if [ "${EDEN_NO_CCACHE:-0}" != "1" ]; then
        EDEN_CCACHE=$(command -v ccache 2>/dev/null || true)
        if [ -z "$EDEN_CCACHE" ]; then
            _eden_brew_pfx=
            if command -v brew >/dev/null 2>&1; then
                _eden_brew_pfx=$(brew --prefix 2>/dev/null || true)
            elif [ -x /opt/homebrew/bin/brew ]; then # probe
                _eden_brew_pfx=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
            elif [ -x /usr/local/bin/brew ]; then # probe
                _eden_brew_pfx=$(/usr/local/bin/brew --prefix 2>/dev/null || true)
            fi
            [ -n "$_eden_brew_pfx" ] && [ -x "$_eden_brew_pfx/bin/ccache" ] && EDEN_CCACHE="$_eden_brew_pfx/bin/ccache"
        fi
        if [ -n "$EDEN_CCACHE" ]; then
            export CCACHE_DIR="${EDEN_CCACHE_DIR:-$BUILD_ROOT/ccache}"
            export CCACHE_BASEDIR="${CCACHE_BASEDIR:-$(dirname "$BUILD_ROOT")}"
            export CCACHE_NOHASHDIR="${CCACHE_NOHASHDIR:-1}"
            export CCACHE_SLOPPINESS="${CCACHE_SLOPPINESS:-time_macros,include_file_mtime,pch_defines,file_stat_matches}"
            export CCACHE_MAXSIZE="${EDEN_CCACHE_MAXSIZE:-20G}"
            mkdir -p "$CCACHE_DIR"
        fi
    fi

    # Cross-compile Swift flags (works identically on macOS and Linux with swift.org toolchain).
    EDEN_SWIFT_LINK_FLAGS="-Xlinker --ld-path=$EDEN_LD"

    export EDEN_ARCH EDEN_CLANG_ARCH EDEN_TRIPLE EDEN_DARWIN_TRIPLE \
        BUILD_ROOT EDEN_TOOLCHAIN EDEN_SYSROOT EDEN_SDKROOT \
        EDEN_CC EDEN_CXX EDEN_AR EDEN_RANLIB EDEN_NM EDEN_STRIP \
        EDEN_LIPO EDEN_LIBTOOL EDEN_LD EDEN_INSTALL_NAME_TOOL EDEN_OTOOL \
        HOST_CC HOST_CXX EDEN_CCACHE EDEN_SWIFT_LINK_FLAGS
}
