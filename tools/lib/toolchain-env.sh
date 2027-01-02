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
# Optional positional overrides: eden_toolchain_init "$ARCH" "$ROOT" "$BUILD_ROOT"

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

eden_lipo_tool() {
    if [ -x /usr/bin/lipo ]; then
        printf '%s\n' /usr/bin/lipo
    elif command -v lipo >/dev/null 2>&1; then
        command -v lipo
    else
        return 1
    fi
}

# An "arm64-runnable" compiler means runnable on this host:
#   Darwin: a Mach-O binary with an arm64/arm64e slice (validated by lipo).
#   Linux:  a host-native ELF executable (ELF machine matches uname -m); no
#           lipo is needed or consulted.
eden_host_arch() {
    _HOST_ARCH=$(uname -m)
    case "$_HOST_ARCH" in
        x86_64|amd64) printf '%s\n' x86_64 ;;
        arm64|aarch64) printf '%s\n' arm64 ;;
        *) printf '%s\n' "$_HOST_ARCH" ;;
    esac
}

_eden_binary_is_host_elf() {
    _ebin=$1
    [ -f "$_ebin" ] || return 1
    # od follows symlinks and works without file/readelf on both hosts.
    # shellcheck disable=SC2046
    set -- $(od -An -tx1 -N 20 "$_ebin" 2>/dev/null) || return 1
    [ $# -ge 20 ] || return 1
    [ "$1" = "7f" ] && [ "$2" = "45" ] && [ "$3" = "4c" ] && [ "$4" = "46" ] || return 1
    _eclass=$5
    _edata=$6
    _et0=${17}
    _et1=${18}
    _em0=${19}
    _em1=${20}
    if [ "$_edata" = "01" ]; then
        _etype="${_et1}${_et0}"
        _emachine="${_em1}${_em0}"
    elif [ "$_edata" = "02" ]; then
        _etype="${_et0}${_et1}"
        _emachine="${_em0}${_em1}"
    else
        return 1
    fi
    case "$_etype" in
        0002|0003) ;;   # ET_EXEC or ET_DYN (PIE)
        *) return 1 ;;
    esac
    case "$(eden_host_arch):$_eclass:$_emachine" in
        x86_64:02:003e|x86_64:01:003e) return 0 ;;
        arm64:02:00b7|arm64:01:00b7) return 0 ;;
    esac
    return 1
}

eden_binary_is_host_runnable() {
    _bin=$1
    [ -f "$_bin" ] || return 1
    case "$(eden_host_os)" in
        Darwin)
            _lipo=$(eden_lipo_tool) || return 1
            _archs=$("$_lipo" -archs "$_bin" 2>/dev/null || true)
            case " $_archs " in
                *" arm64 "*|*" arm64e "*) return 0 ;;
            esac
            return 1
            ;;
        Linux)
            _eden_binary_is_host_elf "$_bin"
            return $?
            ;;
        *)
            return 1
            ;;
    esac
}

# Backwards-compatible name; the rule is host-runnable (see above).
eden_binary_is_arm64_runnable() {
    eden_binary_is_host_runnable "$@"
}

# HOST_CC/HOST_CXX (and CC_FOR_BUILD/BUILD_CC) must always be host-native
# helper compilers, runnable on this host.  Never use an in-tree llvm-arm64
# clang bare as a host compiler: its packaged clang.cfg defaults the target
# to x86_64-apple-darwin.  The system clang produces host output by default.
eden_find_host_clang() {
    if [ -x /usr/bin/clang ] && eden_binary_is_host_runnable /usr/bin/clang; then
        printf '%s\n' /usr/bin/clang
        return 0
    fi
    if [ -n "${EDEN_HOST_CC:-}" ] && [ -x "$EDEN_HOST_CC" ]; then
        if eden_binary_is_host_runnable "$EDEN_HOST_CC"; then
            printf '%s\n' "$EDEN_HOST_CC"
            return 0
        fi
        echo "error: toolchain-env: EDEN_HOST_CC=$EDEN_HOST_CC is not runnable on this host" >&2
        return 1
    fi
    if command -v clang >/dev/null 2>&1; then
        _p=$(command -v clang)
        if eden_binary_is_host_runnable "$_p"; then
            printf '%s\n' "$_p"
            return 0
        fi
    fi
    echo "error: toolchain-env: no host-runnable clang found (expected /usr/bin/clang or clang in PATH)" >&2
    return 1
}

eden_find_host_clangxx() {
    if [ -x /usr/bin/clang++ ] && eden_binary_is_host_runnable /usr/bin/clang++; then
        printf '%s\n' /usr/bin/clang++
        return 0
    fi
    if [ -n "${EDEN_HOST_CXX:-}" ] && [ -x "$EDEN_HOST_CXX" ]; then
        if eden_binary_is_host_runnable "$EDEN_HOST_CXX"; then
            printf '%s\n' "$EDEN_HOST_CXX"
            return 0
        fi
        echo "error: toolchain-env: EDEN_HOST_CXX=$EDEN_HOST_CXX is not runnable on this host" >&2
        return 1
    fi
    if command -v clang++ >/dev/null 2>&1; then
        _p=$(command -v clang++)
        if eden_binary_is_host_runnable "$_p"; then
            printf '%s\n' "$_p"
            return 0
        fi
    fi
    echo "error: toolchain-env: no host-runnable clang++ found (expected /usr/bin/clang++ or clang++ in PATH)" >&2
    return 1
}

# Resolve an in-tree host-runnable clang driver.  Prefer the dedicated
# llvm-arm64 build tree; Darwin uses lipo and Linux inspects the ELF header,
# so no binary is ever executed just to detect its architecture.
eden_find_arm64_clang() {
    for _cand in \
        "${EDEN_NATIVE_CLANG:-}" \
        "${BUILD_ROOT:-}/llvm-arm64/bin/clang-17" \
        "${BUILD_ROOT:-}/llvm-arm64/bin/clang" \
        "${EDEN_TOOLCHAIN:-}/usr/bin/clang-17" \
        "${EDEN_TOOLCHAIN:-}/usr/bin/clang"; do
        [ -n "$_cand" ] || continue
        if eden_binary_is_host_runnable "$_cand"; then
            printf '%s\n' "$_cand"
            return 0
        fi
    done
    echo "error: toolchain-env: no host-runnable clang driver found (looked in ${BUILD_ROOT:-}/llvm-arm64 and ${EDEN_TOOLCHAIN:-}/usr/bin)" >&2
    return 1
}

# Write EDEN_CC/EDEN_CXX wrappers that invoke the host-runnable driver with
# an explicit --target for the current target architecture.  C++ uses
# --driver-mode=g++ because the wrapper execs the clang binary by path.
eden_write_target_compiler_wrappers() {
    _clang=$1
    _target=$2
    _wrapdir=$3
    mkdir -p "$_wrapdir" || return 1
    _umask=$(umask)
    umask 022
    if ! {
        printf '%s\n' '#!/bin/sh' 'unset MACOSX_DEPLOYMENT_TARGET'
        printf 'exec "%s" --target=%s "$@"\n' "$_clang" "$_target"
    } > "$_wrapdir/cc.tmp.$$"; then
        umask "$_umask"
        return 1
    fi
    if ! {
        printf '%s\n' '#!/bin/sh' 'unset MACOSX_DEPLOYMENT_TARGET'
        printf 'exec "%s" --driver-mode=g++ --target=%s "$@"\n' "$_clang" "$_target"
    } > "$_wrapdir/cxx.tmp.$$"; then
        rm -f "$_wrapdir/cc.tmp.$$"
        umask "$_umask"
        return 1
    fi
    chmod 755 "$_wrapdir/cc.tmp.$$" "$_wrapdir/cxx.tmp.$$" || {
        rm -f "$_wrapdir/cc.tmp.$$" "$_wrapdir/cxx.tmp.$$"
        umask "$_umask"
        return 1
    }
    mv -f "$_wrapdir/cc.tmp.$$" "$_wrapdir/cc" || return 1
    mv -f "$_wrapdir/cxx.tmp.$$" "$_wrapdir/cxx" || return 1
    umask "$_umask"
    return 0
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
    if [ "${EDEN_ARCH:-}" = "amd64" ]; then
        _cand="$_broot/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        if [ -n "$_broot" ] && [ -d "$_cand" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
        echo "error: toolchain-env: amd64 SDK missing at $_cand (refusing to fall back to arm64)" >&2
        return 1
    fi
    for _cand in \
        "$( (CDPATH= cd -P -- "$_broot/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$_broot/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")" \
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

    _root="${2:-${EDEN_ROOT:-${ROOT:-}}}"
    if [ -z "${BUILD_ROOT:-}" ]; then
        if [ -n "${3:-}" ]; then
            BUILD_ROOT="$3"
        elif [ -n "${EDEN_BUILD_DIR:-}" ]; then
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
            EDEN_SDKROOT="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
        else
            EDEN_SDKROOT="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        fi
    fi
    if [ "$EDEN_ARCH" = amd64 ]; then
        if [ -L "$EDEN_SDKROOT" ] || [ ! -d "$EDEN_SDKROOT/usr/include" ]; then
            echo "error: toolchain-env: amd64 SDK missing or symlinked at $EDEN_SDKROOT (refusing to fall back to arm64)" >&2
            return 2
        fi
        _eden_sdk_real=$(CDPATH= cd -- "$EDEN_SDKROOT" && pwd -P) || return 2
        case "${_eden_sdk_real##*/}" in
            *arm64*|*aarch64*|EdenOS.sdk)
                echo "error: toolchain-env: amd64 SDK must be EdenOS-amd64.sdk, not $EDEN_SDKROOT (refusing to fall back to arm64)" >&2
                return 2
                ;;
        esac
        for _eden_sdk_lib in "$EDEN_SDKROOT/usr/lib/libSystem.B.dylib" "$EDEN_SDKROOT/usr/lib/libSystem.dylib"; do
            [ -f "$_eden_sdk_lib" ] || continue
            _eden_lipo=$(command -v lipo 2>/dev/null || true)
            if [ -n "$_eden_lipo" ]; then
                _eden_archs=$("$_eden_lipo" -archs "$_eden_sdk_lib" 2>/dev/null || true)
                case " $_eden_archs " in
                    *" x86_64 "*) ;;
                    *)
                        echo "error: toolchain-env: amd64 SDK $_eden_sdk_lib is not x86_64 (archs: ${_eden_archs:-unknown}; refusing to fall back to arm64)" >&2
                        return 2
                        ;;
                esac
            fi
            break
        done
    fi

    # Host compilers for build-time code generators: always native arm64
    # /usr/bin/clang(++).  They are deliberately separate from EDEN_CC/EDEN_CXX.
    HOST_CC=$(eden_find_host_clang) || return 1
    HOST_CXX=$(eden_find_host_clangxx) || return 1
    CC_FOR_BUILD="$HOST_CC"
    BUILD_CC="$HOST_CC"

    # Target tools come from EdenOS's own Default.xctoolchain.  The target
    # compiler is a host-runnable in-tree clang driven through explicit
    # per-architecture wrappers (the packaged clang.cfg defaults to x86_64).
    EDEN_NATIVE_CLANG=$(eden_find_arm64_clang) || return 1
    _eden_wrapdir="$BUILD_ROOT/toolchain-env/$EDEN_ARCH"
    eden_write_target_compiler_wrappers "$EDEN_NATIVE_CLANG" "$EDEN_DARWIN_TRIPLE" "$_eden_wrapdir" || {
        echo "error: toolchain-env: could not write target compiler wrappers in $_eden_wrapdir" >&2
        return 1
    }
    EDEN_TARGET_WRAP_DIR="$_eden_wrapdir"
    EDEN_CC="$_eden_wrapdir/cc"
    EDEN_CXX="$_eden_wrapdir/cxx"
    EDEN_AR="$EDEN_TOOLCHAIN/usr/bin/ar"
    EDEN_RANLIB="$EDEN_TOOLCHAIN/usr/bin/ranlib"
    EDEN_NM="$EDEN_TOOLCHAIN/usr/bin/nm"
    EDEN_STRIP="$EDEN_TOOLCHAIN/usr/bin/strip"
    EDEN_LIPO="$EDEN_TOOLCHAIN/usr/bin/lipo"
    EDEN_LIBTOOL="$EDEN_TOOLCHAIN/usr/bin/libtool"
    EDEN_LD="$EDEN_TOOLCHAIN/usr/bin/ld64"
    EDEN_INSTALL_NAME_TOOL="$EDEN_TOOLCHAIN/usr/bin/install_name_tool"
    EDEN_OTOOL="$EDEN_TOOLCHAIN/usr/bin/otool"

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
        EDEN_NATIVE_CLANG EDEN_TARGET_WRAP_DIR \
        HOST_CC HOST_CXX CC_FOR_BUILD BUILD_CC EDEN_CCACHE EDEN_SWIFT_LINK_FLAGS
}
