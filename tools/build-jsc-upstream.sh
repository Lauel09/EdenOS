#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-jsc-upstream.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream WebKit JavaScriptCore (JSCOnly port: LLInt + Baseline +
# DFG + FTL/B3 JIT + BBQ/OMG WebAssembly + bmalloc/libpas).
#
# Output layout (out-of-tree, never inside EdenOS git):
#   ../build/third_party/webkit/jsc-2.54.5  (sparse checkout)
#   ../build/jsc-arm64/{lib,bin,include,build} (arm64)
#   ../build/jsc-amd64/{lib,bin,include,build} (x86_64)
#
# Usage: tools/build-jsc-upstream.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="$PATH${BREW_PREFIX:+:$BREW_PREFIX/bin}:/usr/local/bin"
CCACHE=$(command -v ccache || true)

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
. "$ROOT/tools/lib/prebuilt-cache.sh"
WEBKIT_TAG="wpewebkit-2.54.5"
WEBKIT_REPO="https://github.com/WebKit/WebKit.git"
# Not shared with build-wpewebkit.sh, whose WPE patches would change this build.
WEBKIT_SRC="$BUILD_ROOT/third_party/webkit/jsc-2.54.5"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
export CCACHE_DIR="${CCACHE_DIR:-$BUILD_ROOT/ccache}"

JSC_INSTALL_NAME="/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Libraries/libJavaScriptCore.dylib"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

fetch_source() {
    mkdir -p "$(dirname "$WEBKIT_SRC")"
    if [ ! -f "$WEBKIT_SRC/Source/JavaScriptCore/CMakeLists.txt" ] || \
       [ ! -f "$WEBKIT_SRC/Source/WTF/wtf/mac/MachExceptions.defs" ]; then
        echo "[fetch] Sparse shallow clone of upstream WebKit ${WEBKIT_TAG} (BSD-2-Clause + LGPL-2.1)..."
        rm -rf "$WEBKIT_SRC"
        git clone --depth 1 --branch "$WEBKIT_TAG" --filter=blob:none --no-checkout \
            "$WEBKIT_REPO" "$WEBKIT_SRC"
        (
            cd "$WEBKIT_SRC"
            git sparse-checkout init --cone
            git sparse-checkout set \
                Source/cmake Source/bmalloc Source/WTF Source/JavaScriptCore \
                Source/ThirdParty/unifdef Source/ThirdParty/gtest \
                Tools/Scripts Tools/TestWebKitAPI
            git checkout "$WEBKIT_TAG"
        )
    else
        echo "[fetch] Using cached upstream WebKit ${WEBKIT_TAG} at $WEBKIT_SRC"
    fi

    # Upstream JSCOnly-on-Darwin fix: TimeZone.cpp already defines
    # listenForTimeZoneChangeNotifications() when USE_TIME_ZONE_CHANGE_NOTIFICATIONS=0,
    # while PlatformJSCOnly.cmake also compiles cocoa/TimeZoneCocoa.cpp on APPLE.
    python3 - "$WEBKIT_SRC/Source/WTF/wtf/cocoa/TimeZoneCocoa.cpp" <<'PY'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
if "USE(TIME_ZONE_CHANGE_NOTIFICATIONS)" not in s:
    s = s.replace(
        "#include <wtf/TimeZone.h>\n",
        "#include <wtf/TimeZone.h>\n\n#if USE(TIME_ZONE_CHANGE_NOTIFICATIONS)\n",
        1,
    ) + "\n#endif // USE(TIME_ZONE_CHANGE_NOTIFICATIONS)\n"
    open(p, "w", encoding="utf-8").write(s)
    print("[patch] Guarded TimeZoneCocoa.cpp with #if USE(TIME_ZONE_CHANGE_NOTIFICATIONS)")
PY

    # EdenOS arm64 EL0 traps direct MRS CNTVCT_EL0; disable the hardware shortcut so
    # UnbarrieredMonotonicTime::now() cleanly delegates to MonotonicTime::now() (mach_absolute_time).
    python3 - "$WEBKIT_SRC/Source/WTF/wtf/UnbarrieredMonotonicTime.h" <<'PY'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
old = "#if OS(DARWIN) && CPU(ARM64)\n#define USE_HARDWARE_UNBARRIERED_MONOTONIC_TIME 1"
new = "#if 0 && OS(DARWIN) && CPU(ARM64)\n#define USE_HARDWARE_UNBARRIERED_MONOTONIC_TIME 1"
if old in s:
    s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)
    print("[patch] Disabled USE_HARDWARE_UNBARRIERED_MONOTONIC_TIME in UnbarrieredMonotonicTime.h")
PY

    # Upstream WebKit hardcodes s_avxCheckState = Set on OS(DARWIN), which traps with
    # SIGILL on non-AVX x86_64 CPUs (e.g. QEMU -cpu Penryn). Always probe CPUID+OSXSAVE.
    python3 - "$WEBKIT_SRC/Source/JavaScriptCore/assembler/MacroAssemblerX86_64.cpp" <<'PY'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
old = """#if OS(DARWIN)
            s_avxCheckState = CPUIDCheckState::Set;
#else
            s_avxCheckState = (cpuid[2] & (1 << 28)) ? CPUIDCheckState::Set : CPUIDCheckState::Clear;
#endif"""
new = """            s_avxCheckState = ((cpuid[2] & (1 << 28)) && (cpuid[2] & (1 << 27))) ? CPUIDCheckState::Set : CPUIDCheckState::Clear;"""
if old in s:
    s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)
    print("[patch] Probing CPUID+OSXSAVE for AVX in MacroAssemblerX86_64.cpp")
PY
}

verify_macho_hygiene() {
    local bin="$1"
    local want_arch="$2"
    local want_id="${3:-}"

    [ -f "$bin" ] || { echo "FAIL: missing $bin" >&2; exit 1; }
    local got_arch
    got_arch=$(lipo -archs "$bin")
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: $bin lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    if [ -n "$want_id" ]; then
        local got_id
        got_id=$(otool -D "$bin" | tail -n 1)
        if [ "$got_id" != "$want_id" ]; then
            echo "FAIL: $bin install_name='$got_id' expected='$want_id'" >&2
            exit 1
        fi
    fi
    if otool -L "$bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: forbidden host path linked in $bin:" >&2
        otool -L "$bin" >&2
        exit 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -qE 'libicu(uc|i18n|io)\.'; then
        echo "FAIL: duplicate ICU library linked in $bin (must use /usr/lib/libicucore.A.dylib):" >&2
        otool -L "$bin" >&2
        exit 1
    fi
    printf "  OK  %-58s arch=%s\n" "${bin#$BUILD_ROOT/}" "$got_arch"
}

build_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local min_ver="11.0"
    local extra_flags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        extra_flags="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local prefix="$BUILD_ROOT/jsc-$arch"
    local work="$prefix/build"

    [ -f "$sysroot/usr/lib/libicucore.A.dylib" ] || {
        echo "FAIL: missing $sysroot/usr/lib/libicucore.A.dylib" >&2
        exit 1
    }

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$prefix"
    fi

    mkdir -p "$work/ICU" "$prefix/lib" "$prefix/bin" "$prefix/include/JavaScriptCore"
    ln -sfn "$sysroot/usr/include" "$work/ICU/Headers"

    echo "=== Building upstream WebKit ${WEBKIT_TAG} JavaScriptCore (JSCOnly) for $arch ($clang_arch) ==="

    local link_flags="-Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system -F$sysroot/System/Library/Frameworks"
    local c_flags="$extra_flags"
    local cxx_flags="$extra_flags"

    # Always reconfigure: the result is cached under the current recipe's hash.
    cmake -S "$WEBKIT_SRC" -B "$work" \
        -G Ninja \
        -DPORT=JSCOnly \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$clang_arch" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$min_ver" \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
        -DCMAKE_C_COMPILER_LAUNCHER="$CCACHE" \
        -DCMAKE_CXX_COMPILER_LAUNCHER="$CCACHE" \
        -DCMAKE_C_FLAGS="$c_flags" \
        -DCMAKE_CXX_FLAGS="$cxx_flags" \
        -DICU_INCLUDE_DIRS="$sysroot/usr/include" \
        -DICU_I18N_LIBRARY="$sysroot/usr/lib/libicucore.A.dylib" \
        -DICU_UC_LIBRARY="$sysroot/usr/lib/libicucore.A.dylib" \
        -DICU_DATA_LIBRARY="$sysroot/usr/lib/libicucore.A.dylib" \
        -DENABLE_JIT=ON \
        -DENABLE_DFG_JIT=ON \
        -DENABLE_FTL_JIT=ON \
        -DENABLE_WEBASSEMBLY=ON \
        -DENABLE_WEBASSEMBLY_BBQJIT=ON \
        -DENABLE_WEBASSEMBLY_OMGJIT=ON \
        -DUSE_SYSTEM_MALLOC=OFF \
        -DENABLE_API_TESTS=OFF \
        -DENABLE_MINIBROWSER=OFF \
        -DENABLE_REMOTE_INSPECTOR=OFF \
        -DCMAKE_SHARED_LINKER_FLAGS="$link_flags" \
        -DCMAKE_EXE_LINKER_FLAGS="$link_flags" \
        -DCMAKE_INSTALL_NAME_DIR="/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Libraries" \
        -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON

    ninja -C "$work" -j"$JOBS" JavaScriptCore jsc

    local raw_dylib="$work/lib/JavaScriptCore.framework/Versions/1.0.0/JavaScriptCore"
    local raw_jsc="$work/bin/jsc"
    [ -f "$raw_dylib" ] || { echo "FAIL: missing $raw_dylib" >&2; exit 1; }
    [ -f "$raw_jsc" ] || { echo "FAIL: missing $raw_jsc" >&2; exit 1; }

    local raw_id
    raw_id=$(otool -D "$raw_dylib" | tail -n 1)

    cp -f "$raw_dylib" "$prefix/lib/libJavaScriptCore.dylib"
    chmod 755 "$prefix/lib/libJavaScriptCore.dylib"
    install_name_tool -id "$JSC_INSTALL_NAME" "$prefix/lib/libJavaScriptCore.dylib"
    codesign -s - -f "$prefix/lib/libJavaScriptCore.dylib" >/dev/null 2>&1 || true

    cp -f "$raw_jsc" "$prefix/bin/jsc"
    chmod 755 "$prefix/bin/jsc"
    if [ "$raw_id" != "$JSC_INSTALL_NAME" ]; then
        install_name_tool -change "$raw_id" "$JSC_INSTALL_NAME" "$prefix/bin/jsc"
    fi
    codesign -s - -f "$prefix/bin/jsc" >/dev/null 2>&1 || true

    # Stage public upstream C API headers
    cp -f \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSBase.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSContextRef.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSObjectRef.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSStringRef.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSStringRefCF.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSTypedArray.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JSValueRef.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/JavaScript.h" \
        "$WEBKIT_SRC/Source/JavaScriptCore/API/WebKitAvailability.h" \
        "$prefix/include/JavaScriptCore/"

    verify_macho_hygiene "$prefix/lib/libJavaScriptCore.dylib" "$clang_arch" "$JSC_INSTALL_NAME"
    verify_macho_hygiene "$prefix/bin/jsc" "$clang_arch"
}

RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-jsc-upstream.sh")
pkg_name() { prebuilt_pkg_name jsc "${WEBKIT_TAG#wpewebkit-}" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
[ -z "$PREBUILT_TODO" ] || fetch_source
for arch in $PREBUILT_TODO; do
    build_arch "$arch"
    prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" "jsc-$arch/lib" "jsc-$arch/bin" "jsc-$arch/include"
done

echo "=== build-jsc-upstream.sh DONE (arch=$ARCH_MODE) ==="
