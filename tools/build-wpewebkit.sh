#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-wpewebkit.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream WPE WebKit 2.54.5 (-DPORT=WPE, Skia CPU rasterizer)
# and WPEPlatform-Eden (2x Retina BGRA8 IOSurface over UNIX socketpair).
#
# Usage:
#   sh tools/build-wpewebkit.sh [--arch arm64|amd64|both] [--clean] [--from-source]
#   WPE_JOBS=N overrides the default of 4 parallel compile jobs.
#   Verified builds are cached in ../build/prebuilt-cache, keyed by the recipe
#   (patches + configure flags), and reused unless --clean or --from-source.
set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
_base_path="/usr/bin:/bin:/usr/sbin:/sbin"
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _base_path="$_base_path:$BREW_PREFIX/bin"
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/opt/bison/bin" ] && _base_path="$BREW_PREFIX/opt/bison/bin:$_base_path"
export PATH="$_base_path:/usr/local/bin${PATH:+:$PATH}"
PKG_CONFIG_BIN=$(command -v pkg-config || true)
GLIB_COMPILE_RESOURCES_BIN=$(command -v glib-compile-resources || true)
[ -n "$PKG_CONFIG_BIN" ] || { echo "error: pkg-config not found in PATH" >&2; exit 1; }
[ -n "$GLIB_COMPILE_RESOURCES_BIN" ] || { echo "error: glib-compile-resources not found in PATH" >&2; exit 1; }

SCRIPT_DIR=$(cd "$(dirname -- "$0")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_ROOT=$(cd "$ROOT/.." && pwd)/build
THIRD_PARTY="$BUILD_ROOT/third_party"
DEPS_ROOT="$THIRD_PARTY/wpe-deps"
WEBKIT_TAG="wpewebkit-2.54.5"
WEBKIT_SRC="$THIRD_PARTY/webkit/webkit-2.54.5"
EDEN_PLAT_SRC="$ROOT/Libraries/WebKitEngine/WPEPlatformEden"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${WPE_JOBS:-4}
. "$ROOT/tools/lib/prebuilt-cache.sh"
CCACHE=$(command -v ccache || true)

export CCACHE_DIR="$BUILD_ROOT/ccache"
export PYTHONPATH="$THIRD_PARTY/.mesa-pylib${PYTHONPATH:+:$PYTHONPATH}"
mkdir -p "$CCACHE_DIR" "$DEPS_ROOT/tarballs" "$DEPS_ROOT/src"

ARCH_MODE="both"
DO_CLEAN=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "error: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            DO_CLEAN=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        -h|--help)
            echo "Usage: sh tools/build-wpewebkit.sh [--arch arm64|amd64|both] [--clean] [--from-source]"
            exit 0
            ;;
        *)
            echo "error: unknown argument '$1'" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "error: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

run_meson() {
    /usr/bin/python3 -m mesonbuild.mesonmain "$@"
}

fetch_tarball() {
    _file="$1"
    _url="$2"
    if [ ! -f "$DEPS_ROOT/tarballs/$_file" ]; then
        echo "=== Downloading $_file ==="
        curl -fL --retry 3 -o "$DEPS_ROOT/tarballs/$_file.tmp" "$_url"
        mv "$DEPS_ROOT/tarballs/$_file.tmp" "$DEPS_ROOT/tarballs/$_file"
    fi
}

# wpe-recipe-begin
ensure_dep_sources() {
    fetch_tarball "libpng-1.6.47.tar.xz" "https://downloads.sourceforge.net/project/libpng/libpng16/1.6.47/libpng-1.6.47.tar.xz"
    fetch_tarball "fontconfig-2.15.0.tar.xz" "https://www.freedesktop.org/software/fontconfig/release/fontconfig-2.15.0.tar.xz"
    fetch_tarball "libepoxy-1.5.10.tar.xz" "https://download.gnome.org/sources/libepoxy/1.5/libepoxy-1.5.10.tar.xz"
    fetch_tarball "libgpg-error-1.51.tar.bz2" "https://www.gnupg.org/ftp/gcrypt/libgpg-error/libgpg-error-1.51.tar.bz2"
    fetch_tarball "libgcrypt-1.11.0.tar.bz2" "https://www.gnupg.org/ftp/gcrypt/libgcrypt/libgcrypt-1.11.0.tar.bz2"
    fetch_tarball "libtasn1-4.20.0.tar.gz" "https://ftp.gnu.org/gnu/libtasn1/libtasn1-4.20.0.tar.gz"
    fetch_tarball "libxkbcommon-1.7.0.tar.gz" "https://github.com/xkbcommon/libxkbcommon/archive/refs/tags/xkbcommon-1.7.0.tar.gz"

    [ -d "$DEPS_ROOT/src/libpng-1.6.47" ] || tar -xJf "$DEPS_ROOT/tarballs/libpng-1.6.47.tar.xz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/fontconfig-2.15.0" ] || tar -xJf "$DEPS_ROOT/tarballs/fontconfig-2.15.0.tar.xz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libepoxy-1.5.10" ] || tar -xJf "$DEPS_ROOT/tarballs/libepoxy-1.5.10.tar.xz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libgpg-error-1.51" ] || tar -xjf "$DEPS_ROOT/tarballs/libgpg-error-1.51.tar.bz2" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libgcrypt-1.11.0" ] || tar -xjf "$DEPS_ROOT/tarballs/libgcrypt-1.11.0.tar.bz2" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libtasn1-4.20.0" ] || tar -xzf "$DEPS_ROOT/tarballs/libtasn1-4.20.0.tar.gz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libxkbcommon-xkbcommon-1.7.0" ] || tar -xzf "$DEPS_ROOT/tarballs/libxkbcommon-1.7.0.tar.gz" -C "$DEPS_ROOT/src"

    # Idempotent libepoxy Darwin EGL enablement
    /usr/bin/python3 - "$DEPS_ROOT/src/libepoxy-1.5.10" << 'PYEOF'
import os, sys
root = sys.argv[1]
h = os.path.join(root, "src/dispatch_common.h")
s = open(h).read()
if "#define PLATFORM_HAS_EGL 0" in s:
    s = s.replace("#define PLATFORM_HAS_EGL 0", "#define PLATFORM_HAS_EGL ENABLE_EGL", 1)
    open(h, "w").write(s)

c = os.path.join(root, "src/dispatch_common.c")
s = open(c).read()
needle = '#define OPENGL_LIB "/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL"'
if needle in s and '#define EGL_LIB "libEGL.dylib"' not in s:
    rep = needle + '\n#define EGL_LIB "libEGL.dylib"\n#define GLES1_LIB "libGLESv1_CM.dylib"\n#define GLES2_LIB "libGLESv2.dylib"'
    s = s.replace(needle, rep, 1)
    open(c, "w").write(s)
PYEOF

}

ensure_webkit_source() {
    # Ensure WebKit 2.54.5 sparse checkout includes WPE/WebCore/WebKit/Skia
    if [ ! -d "$WEBKIT_SRC/.git" ]; then
        mkdir -p "$(dirname -- "$WEBKIT_SRC")"
        git clone --depth 1 --branch "$WEBKIT_TAG" --filter=blob:none --sparse \
            https://github.com/WebKit/WebKit.git "$WEBKIT_SRC"
    fi
    if [ ! -d "$WEBKIT_SRC/Source/WebKit" ] || [ ! -d "$WEBKIT_SRC/Source/JavaScriptCore" ]; then
        git -C "$WEBKIT_SRC" sparse-checkout add \
            Source/cmake Source/bmalloc Source/WTF Source/JavaScriptCore \
            Source/ThirdParty/unifdef Source/ThirdParty/gtest Tools/Scripts Tools/TestWebKitAPI \
            Source/WebCore Source/WebKit Source/ThirdParty/skia Source/ThirdParty/xdgmime Tools/glib
    fi

    # Idempotent minimal Darwin+WPE patches on upstream WebKit 2.54.5
    /usr/bin/python3 - "$WEBKIT_SRC" << 'PYEOF'
import os, sys
wk = sys.argv[1]

# 1. Source/WebCore/CMakeLists.txt: skip Apple ld64 framework linker options on WPE
p = os.path.join(wk, "Source/WebCore/CMakeLists.txt")
s = open(p).read()
old = "if (APPLE)\n    # Use target_link_options with LINKER:"
new = 'if (APPLE AND NOT PORT STREQUAL "WPE")\n    # Use target_link_options with LINKER:'
if old in s:
    open(p, "w").write(s.replace(old, new, 1))

# 2. Source/WebKit/CMakeLists.txt: skip WebKitLegacy / -fobjc-weak on WPE
p = os.path.join(wk, "Source/WebKit/CMakeLists.txt")
s = open(p).read()
s2 = s.replace("if (APPLE)\n    list(APPEND WebKit_FRAMEWORKS WebKitLegacy)",
               'if (APPLE AND NOT PORT STREQUAL "WPE")\n    list(APPEND WebKit_FRAMEWORKS WebKitLegacy)')
s2 = s2.replace("if (APPLE)\n    WEBKIT_ADD_TARGET_CXX_FLAGS(WebKit -fobjc-weak)",
                'if (APPLE AND NOT PORT STREQUAL "WPE")\n    WEBKIT_ADD_TARGET_CXX_FLAGS(WebKit -fobjc-weak)')
if s2 != s:
    open(p, "w").write(s2)

# 3. Source/WebCore/crypto/keys/*: use gcrypt (not CommonCrypto) on WPE
for rel in [
    "Source/WebCore/crypto/keys/CryptoKeyRSA.h",
    "Source/WebCore/crypto/keys/CryptoKeyEC.h",
    "Source/WebCore/crypto/keys/CryptoKeyEC.cpp",
]:
    p = os.path.join(wk, rel)
    s = open(p).read()
    s2 = s.replace("#if OS(DARWIN) && !PLATFORM(GTK)\n",
                   "#if OS(DARWIN) && !PLATFORM(GTK) && !PLATFORM(WPE)\n")
    if s2 != s:
        open(p, "w").write(s2)

# 4. Source/WTF/wtf/PlatformWPE.cmake: guard Linux-only sources and add Darwin MachExceptions + MemoryFootprintCocoa
p = os.path.join(wk, "Source/WTF/wtf/PlatformWPE.cmake")
s = open(p).read()
if "elseif (APPLE)" not in s:
    s = s.replace("    linux/CurrentProcessMemoryStatus.cpp\n    linux/HighPriorityThreads.cpp\n", "", 1)
    apple_block = """elseif (APPLE)
    find_program(Mig_EXECUTABLE mig REQUIRED)
    file(COPY mac/MachExceptions.defs DESTINATION ${WTF_DERIVED_SOURCES_DIR})
    add_custom_command(
        OUTPUT
            ${WTF_DERIVED_SOURCES_DIR}/MachExceptionsServer.h
            ${WTF_DERIVED_SOURCES_DIR}/mach_exc.h
            ${WTF_DERIVED_SOURCES_DIR}/mach_excServer.c
            ${WTF_DERIVED_SOURCES_DIR}/mach_excUser.c
        MAIN_DEPENDENCY mac/MachExceptions.defs
        WORKING_DIRECTORY ${WTF_DERIVED_SOURCES_DIR}
        COMMAND ${Mig_EXECUTABLE} -header mach_exc.h -user mach_excUser.c
            -sheader MachExceptionsServer.h -server mach_excServer.c
            -DMACH_EXC_SERVER_TASKIDTOKEN_STATE -isysroot ${CMAKE_OSX_SYSROOT}
            MachExceptions.defs
        VERBATIM)
    list(APPEND WTF_SOURCES
        cocoa/MemoryFootprintCocoa.cpp
        generic/MemoryPressureHandlerGeneric.cpp
        ${WTF_DERIVED_SOURCES_DIR}/mach_excServer.c
        ${WTF_DERIVED_SOURCES_DIR}/mach_excUser.c
    )
else ()"""
    s = s.replace("else ()", apple_block, 1)
    s += """
if (CMAKE_SYSTEM_NAME MATCHES "Linux")
    list(APPEND WTF_SOURCES
        linux/CurrentProcessMemoryStatus.cpp
        linux/HighPriorityThreads.cpp
    )
endif ()
"""
    open(p, "w").write(s)

# 5. Source/WebCore/platform/generic/ScrollbarsControllerGeneric.{h,cpp}: TZone allocation for Darwin 64-bit
h = os.path.join(wk, "Source/WebCore/platform/generic/ScrollbarsControllerGeneric.h")
s = open(h).read()
if "WTF_DEPRECATED_MAKE_FAST_ALLOCATED(ScrollbarsControllerGeneric);" in s:
    s = s.replace("#include <wtf/CheckedPtr.h>\n", "#include <wtf/CheckedPtr.h>\n#include <wtf/TZoneMalloc.h>\n", 1)
    s = s.replace("WTF_DEPRECATED_MAKE_FAST_ALLOCATED(ScrollbarsControllerGeneric);",
                  "WTF_MAKE_TZONE_ALLOCATED(ScrollbarsControllerGeneric);", 1)
    open(h, "w").write(s)

c = os.path.join(wk, "Source/WebCore/platform/generic/ScrollbarsControllerGeneric.cpp")
s = open(c).read()
if "WTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollbarsControllerGeneric);" not in s:
    s = s.replace('#include "ScrollbarsControllerInlines.h"\n',
                  '#include "ScrollbarsControllerInlines.h"\n#include <wtf/TZoneMallocInlines.h>\n', 1)
    s = s.replace("namespace WebCore {\n",
                  "namespace WebCore {\n\nWTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollbarsControllerGeneric);\n", 1)
    open(c, "w").write(s)

# 6. Source/WebKit/Platform/IPC/* & WebCoreArgumentCoders.serialization.in: prefer UNIX_DOMAIN_SOCKETS over Mach on Darwin+WPE
for rel in [
    "Source/WebKit/Platform/IPC/Attachment.h",
    "Source/WebKit/Platform/IPC/Connection.h",
    "Source/WebKit/Platform/IPC/Connection.cpp",
    "Source/WebKit/Platform/IPC/ConnectionHandle.serialization.in",
    "Source/WebKit/NetworkProcess/NetworkProcess.cpp",
    "Source/WebKit/NetworkProcess/NetworkConnectionToWebProcess.cpp",
    "Source/WebKit/UIProcess/WebProcessProxy.cpp",
    "Source/WebKit/UIProcess/Network/NetworkProcessProxy.cpp",
    "Source/WebKit/WebProcess/WebProcess.cpp",
]:
    p = os.path.join(wk, rel)
    s = open(p).read()
    s2 = s.replace("#if OS(DARWIN)\n", "#if OS(DARWIN) && !USE(UNIX_DOMAIN_SOCKETS)\n")
    if s2 != s:
        open(p, "w").write(s2)

p = os.path.join(wk, "Source/WebKit/Shared/WebCoreArgumentCoders.serialization.in")
s = open(p).read()
old_hdr = "#if OS(DARWIN)\nheader: <wtf/MachSendRight.h>\n#endif"
new_hdr = "#if OS(DARWIN) && !USE(UNIX_DOMAIN_SOCKETS)\nheader: <wtf/MachSendRight.h>\n#endif"
s2 = s.replace(old_hdr, new_hdr, 1)
old_shm = "#if OS(DARWIN)\n    [Validator='!!m_handle && *m_handle'] MachSendRight m_handle;\n#endif"
new_shm = "#if OS(DARWIN) && !USE(UNIX_DOMAIN_SOCKETS)\n    [Validator='!!m_handle && *m_handle'] MachSendRight m_handle;\n#endif"
s2 = s2.replace(old_shm, new_shm, 1)
if s2 != s:
    open(p, "w").write(s2)

# 7. Source/WebKit/UIProcess/API/C/{WKNativeEvent.h,WKPagePrivate.h}: guard __APPLE__ for BUILDING_WPE__
p = os.path.join(wk, "Source/WebKit/UIProcess/API/C/WKNativeEvent.h")
s = open(p).read()
s2 = s.replace("#if defined(__APPLE__) && !TARGET_OS_IPHONE && !defined(BUILDING_GTK__)\n",
               "#if defined(__APPLE__) && !TARGET_OS_IPHONE && !defined(BUILDING_GTK__) && !defined(BUILDING_WPE__)\n")
if s2 != s:
    open(p, "w").write(s2)

p = os.path.join(wk, "Source/WebKit/UIProcess/API/C/WKPagePrivate.h")
s = open(p).read()
s2 = s.replace("#if !defined(__APPLE__)\n",
               "#if !defined(__APPLE__) || defined(BUILDING_WPE__)\n")
if s2 != s:
    open(p, "w").write(s2)

# 8. Source/WebKit/UIProcess/wpe/AcceleratedBackingStore.cpp: guard DRM_FORMAT_XRGB8888 when LIBDRM is OFF
p = os.path.join(wk, "Source/WebKit/UIProcess/wpe/AcceleratedBackingStore.cpp")
s = open(p).read()
old_drm = "        if (wpe_buffer_dma_buf_get_format(dmaBuffer) == DRM_FORMAT_XRGB8888)\n            alphaType = kOpaque_SkAlphaType;"
new_drm = "#ifdef DRM_FORMAT_XRGB8888\n        if (wpe_buffer_dma_buf_get_format(dmaBuffer) == DRM_FORMAT_XRGB8888)\n            alphaType = kOpaque_SkAlphaType;\n#endif"
if old_drm in s and "#ifdef DRM_FORMAT_XRGB8888" not in s:
    open(p, "w").write(s.replace(old_drm, new_drm, 1))

# 9. Source/WTF/wtf/PlatformUse.h: disable Apple Accelerate framework on WPE
p = os.path.join(wk, "Source/WTF/wtf/PlatformUse.h")
s = open(p).read()
s2 = s.replace("#if OS(DARWIN) && !PLATFORM(GTK)\n#define USE_ACCELERATE 1",
               "#if OS(DARWIN) && !PLATFORM(GTK) && !PLATFORM(WPE)\n#define USE_ACCELERATE 1")
if s2 != s:
    open(p, "w").write(s2)

# 10. Link fixes for Darwin+WPE (SkStrikeRef, CryptoKey::randomData, TZone impls, bmalloc ProcessCheck)
p = os.path.join(wk, "Source/ThirdParty/skia/CMakeLists.txt")
s = open(p).read()
if "src/core/SkStrikeRef.cpp" not in s:
    open(p, "w").write(s.replace("    src/core/SkStrike.cpp\n", "    src/core/SkStrike.cpp\n    src/core/SkStrikeRef.cpp\n", 1))

p = os.path.join(wk, "Source/WebCore/crypto/CryptoKey.cpp")
s = open(p).read()
s2 = s.replace("#if !OS(DARWIN) || PLATFORM(GTK)\n", "#if !OS(DARWIN) || PLATFORM(GTK) || PLATFORM(WPE)\n")
if s2 != s:
    open(p, "w").write(s2)

p = os.path.join(wk, "Source/WebCore/page/scrolling/coordinated/ScrollerCoordinated.cpp")
s = open(p).read()
if "WTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollerPairCoordinated);\n" in s:
    s = s.replace("WTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollerPairCoordinated);\n",
                  "" if "WTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollerCoordinated);" in s else "WTF_MAKE_TZONE_ALLOCATED_IMPL(ScrollerCoordinated);\n", 1)
    open(p, "w").write(s)

p = os.path.join(wk, "Source/WebCore/platform/graphics/skia/ImageBufferSkiaAcceleratedBackend.cpp")
s = open(p).read()
if "WTF_MAKE_TZONE_ALLOCATED_IMPL(SkiaSwitchableCanvas);" not in s:
    open(p, "w").write(s.replace("WTF_MAKE_TZONE_ALLOCATED_IMPL(ImageBufferSkiaAcceleratedBackend);\n",
                                 "WTF_MAKE_TZONE_ALLOCATED_IMPL(ImageBufferSkiaAcceleratedBackend);\nWTF_MAKE_TZONE_ALLOCATED_IMPL(SkiaSwitchableCanvas);\n", 1))

p = os.path.join(wk, "Source/WTF/wtf/glib/RunLoopGLib.cpp")
s = open(p).read()
if "WTF_MAKE_TZONE_ALLOCATED_IMPL(ActivityObserver);" not in s:
    s = s.replace("#include <wtf/glib/ActivityObserver.h>\n",
                  "#include <wtf/glib/ActivityObserver.h>\n#include <wtf/TZoneMallocInlines.h>\n", 1)
    s = s.replace("namespace WTF {\n",
                  "namespace WTF {\n\nWTF_MAKE_TZONE_ALLOCATED_IMPL(ActivityObserver);\n", 1)
    open(p, "w").write(s)

p = os.path.join(wk, "Source/bmalloc/bmalloc/bmalloc.cpp")
s = open(p).read()
if "const char* processNameString()" not in s:
    stub = """
#if BOS(DARWIN)
#include <stdlib.h>
namespace bmalloc {
const char* processNameString() { const char* p = getprogname(); return p ? p : "wpe"; }
bool shouldAllowMiniMode() { return true; }
#if BPLATFORM(COCOA) && !BPLATFORM(WATCHOS)
bool gigacageEnabledForProcess() { return true; }
#endif
}
#endif
"""
    open(p, "w").write(s + stub)

# 11. Source/WebKit/Platform/IPC/unix/IPCUtilitiesUnix.cpp: Darwin AF_UNIX lacks SOCK_SEQPACKET; use SOCK_DGRAM + 64K buf
p = os.path.join(wk, "Source/WebKit/Platform/IPC/unix/IPCUtilitiesUnix.cpp")
s = open(p).read()
s = s.replace("socketType = SOCK_STREAM;", "socketType = SOCK_DGRAM;")
if "socketType == SOCK_SEQPACKET" not in s:
    old = "    std::array<int, 2> sockets;\n"
    new = "    std::array<int, 2> sockets;\n#if OS(DARWIN)\n    if (socketType == SOCK_SEQPACKET)\n        socketType = SOCK_DGRAM;\n#endif\n"
    if old in s:
        s = s.replace(old, new, 1)
if "SO_SNDBUF" not in s:
    old2 = "    RELEASE_ASSERT(socketpair(AF_UNIX, socketType, 0, sockets.data()) != -1);\n"
    new2 = """    RELEASE_ASSERT(socketpair(AF_UNIX, socketType, 0, sockets.data()) != -1);
#if OS(DARWIN)
    if (socketType == SOCK_DGRAM) {
        int bufSize = 65536;
        setsockopt(sockets[0], SOL_SOCKET, SO_SNDBUF, &bufSize, sizeof(bufSize));
        setsockopt(sockets[0], SOL_SOCKET, SO_RCVBUF, &bufSize, sizeof(bufSize));
        setsockopt(sockets[1], SOL_SOCKET, SO_SNDBUF, &bufSize, sizeof(bufSize));
        setsockopt(sockets[1], SOL_SOCKET, SO_RCVBUF, &bufSize, sizeof(bufSize));
    }
#endif
"""
    if old2 in s:
        s = s.replace(old2, new2, 1)
open(p, "w").write(s)

# 12. Pure Skia CPU mode on Darwin+WPE without libEGL.dylib
p = os.path.join(wk, "Source/WebCore/platform/graphics/egl/PlatformDisplaySurfaceless.cpp")
s = open(p).read()
if "epoxy_has_egl()" not in s:
    old = "    const char* extensions = eglQueryString(nullptr, EGL_EXTENSIONS);\n"
    new = "    if (!epoxy_has_egl())\n        return nullptr;\n    const char* extensions = eglQueryString(nullptr, EGL_EXTENSIONS);\n"
    if old in s:
        open(p, "w").write(s.replace(old, new, 1))

p = os.path.join(wk, "Source/WebKit/WebProcess/glib/WebProcessGLib.cpp")
s = open(p).read()
old_crash = '    WTFLogAlways("Could not create EGL display: no supported platform available. Aborting...");\n    CRASH();'
new_ret = '    if (!m_rendererBufferTransportMode.contains(RendererBufferTransportMode::Hardware))\n        return;\n    WTFLogAlways("Could not create EGL display: no supported platform available. Aborting...");\n    CRASH();'
if old_crash in s and "!m_rendererBufferTransportMode.contains(RendererBufferTransportMode::Hardware))\n        return;" not in s:
    open(p, "w").write(s.replace(old_crash, new_ret, 1))

p = os.path.join(wk, "Source/WebKit/WebProcess/WebPage/CoordinatedGraphics/DrawingAreaCoordinatedGraphicsGLib.cpp")
s = open(p).read()
if "#include <WebCore/PlatformDisplay.h>" not in s:
    s = s.replace("#include <WebCore/Page.h>\n", "#include <WebCore/Page.h>\n#include <WebCore/PlatformDisplay.h>\n", 1)
old_up = "    settings.setForceCompositingMode(store.getBoolValueForKey(WebPreferencesKey::forceCompositingModeKey()));\n"
new_up = """    if (!WebCore::PlatformDisplay::sharedDisplayIfExists()) {
        settings.setAcceleratedCompositingEnabled(false);
        settings.setHardwareAccelerationEnabled(false);
        settings.setForceCompositingMode(false);
    } else
        settings.setForceCompositingMode(store.getBoolValueForKey(WebPreferencesKey::forceCompositingModeKey()));
"""
if old_up in s and "settings.setAcceleratedCompositingEnabled(false);" not in s:
    s = s.replace(old_up, new_up, 1)
old_ac = "    if (webPage->corePage()->settings().acceleratedCompositingEnabled())\n"
new_ac = "    if (webPage->corePage()->settings().acceleratedCompositingEnabled() && WebCore::PlatformDisplay::sharedDisplayIfExists())\n"
if old_ac in s:
    s = s.replace(old_ac, new_ac, 1)
open(p, "w").write(s)

p = os.path.join(wk, "Source/WebKit/WebProcess/WebPage/CoordinatedGraphics/AcceleratedSurface.cpp")
s = open(p).read()
old_ha = "    , m_hardwareAccelerationEnabled(webPage.corePage()->settings().hardwareAccelerationEnabled())\n"
new_ha = "    , m_hardwareAccelerationEnabled(webPage.corePage()->settings().hardwareAccelerationEnabled() && WebCore::PlatformDisplay::sharedDisplayIfExists())\n"
if old_ha in s:
    open(p, "w").write(s.replace(old_ha, new_ha, 1))

# 13. x86_64 Penryn no-AVX guards (Skia CMake/opts + JSC probe trampoline)
p = os.path.join(wk, "Source/ThirdParty/skia/CMakeLists.txt")
s = open(p).read()
old_skia_x86 = "if (WTF_CPU_X86 OR WTF_CPU_X86_64)\n"
new_skia_x86 = "if ((WTF_CPU_X86 OR WTF_CPU_X86_64) AND NOT EDEN_DISABLE_X86_AVX)\n"
if old_skia_x86 in s:
    open(p, "w").write(s.replace(old_skia_x86, new_skia_x86, 1))

p = os.path.join(wk, "Source/ThirdParty/skia/src/opts/SkOpts_SetTarget.h")
s = open(p).read()
old_avx = '''    #elif SK_OPTS_TARGET == SK_OPTS_TARGET_AVX

        #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_AVX
        #define SK_OPTS_NS avx

        #if defined(__clang__)
            #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1,sse4.2,avx"))), apply_to=function)
        #elif defined(__GNUC__)
            #pragma GCC push_options
            #pragma GCC target("sse2,ssse3,sse4.1,sse4.2,avx")
        #endif'''
new_avx = '''    #elif SK_OPTS_TARGET == SK_OPTS_TARGET_AVX

        #ifdef EDEN_DISABLE_X86_AVX
            #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_SSE41
            #define SK_OPTS_NS avx
            #if defined(__clang__)
                #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1"))), apply_to=function)
            #elif defined(__GNUC__)
                #pragma GCC push_options
                #pragma GCC target("sse2,ssse3,sse4.1")
            #endif
        #else
            #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_AVX
            #define SK_OPTS_NS avx

            #if defined(__clang__)
                #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1,sse4.2,avx"))), apply_to=function)
            #elif defined(__GNUC__)
                #pragma GCC push_options
                #pragma GCC target("sse2,ssse3,sse4.1,sse4.2,avx")
            #endif
        #endif'''
if old_avx in s:
    s = s.replace(old_avx, new_avx, 1)
old_ml3 = '''    #elif SK_OPTS_TARGET == SK_OPTS_TARGET_ML3

        #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_AVX2
        #define SK_OPTS_NS ml3

        #if defined(__clang__)
            #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1,sse4.2,avx,avx2,bmi,bmi2,f16c,fma"))), apply_to=function)
        #elif defined(__GNUC__)
            #pragma GCC push_options
            #pragma GCC target("sse2,ssse3,sse4.1,sse4.2,avx,avx2,bmi,bmi2,f16c,fma")
        #endif'''
new_ml3 = '''    #elif SK_OPTS_TARGET == SK_OPTS_TARGET_ML3

        #ifdef EDEN_DISABLE_X86_AVX
            #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_SSE41
            #define SK_OPTS_NS ml3
            #if defined(__clang__)
                #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1"))), apply_to=function)
            #elif defined(__GNUC__)
                #pragma GCC push_options
                #pragma GCC target("sse2,ssse3,sse4.1")
            #endif
        #else
            #define SK_CPU_X64_LEVEL SK_CPU_X64_LEVEL_AVX2
            #define SK_OPTS_NS ml3

            #if defined(__clang__)
                #pragma clang attribute push(__attribute__((target("sse2,ssse3,sse4.1,sse4.2,avx,avx2,bmi,bmi2,f16c,fma"))), apply_to=function)
            #elif defined(__GNUC__)
                #pragma GCC push_options
                #pragma GCC target("sse2,ssse3,sse4.1,sse4.2,avx,avx2,bmi,bmi2,f16c,fma")
            #endif
        #endif'''
if old_ml3 in s:
    s = s.replace(old_ml3, new_ml3, 1)
open(p, "w").write(s)

p = os.path.join(wk, "Source/JavaScriptCore/assembler/MacroAssemblerX86_64.cpp")
s = open(p).read()
s = s.replace("#if !OS(DARWIN)\n#define PROBE_XMM_SAVE_MOVAPS", "#if !OS(DARWIN) || defined(EDEN_DISABLE_X86_AVX)\n#define PROBE_XMM_SAVE_MOVAPS", 1)
old_tramp = "#if OS(DARWIN)\n// On macOS, all x86_64 CPUs support AVX. Use vmovaps unconditionally."
new_tramp = "#if OS(DARWIN) && defined(EDEN_DISABLE_X86_AVX)\nDEFINE_PROBE_TRAMPOLINE(ctiMasmProbeTrampoline, PROBE_XMM_SAVE_MOVAPS, PROBE_XMM_RESTORE_MOVAPS,\n    ctiMasmProbeTrampolineCopyLoop, ctiMasmProbeTrampolineProbeStateIsSafe, ctiMasmProbeTrampolineRestoreRegisters)\n#elif OS(DARWIN)\n// On macOS, all x86_64 CPUs support AVX. Use vmovaps unconditionally."
if old_tramp in s and "#if OS(DARWIN) && defined(EDEN_DISABLE_X86_AVX)" not in s:
    s = s.replace(old_tramp, new_tramp, 1)
open(p, "w").write(s)

p = os.path.join(wk, "Source/JavaScriptCore/llint/InPlaceInterpreter64.asm")
s = open(p).read()
simd_start = s.find("## SIMD Instructions ##")
simd_end = s.find("## Atomic instructions ##")
if simd_start != -1 and simd_end != -1 and simd_end > simd_start:
    mid = s[simd_start:simd_end]
    mid2 = mid.replace("    elsif X86_64\n", "    elsif X86_64 and C_LOOP\n")
    if mid2 != mid:
        open(p, "w").write(s[:simd_start] + mid2 + s[simd_end:])

p = os.path.join(wk, "Source/WebCore/platform/graphics/ColorLuminance.cpp")
s = open(p).read()
old_cr = """double contrastRatio(const Color& colorA, const Color& colorB)
{
    return colorA.callOnUnderlyingType([&] (const auto& underlyingColorA) {
        return colorB.callOnUnderlyingType([&] (const auto& underlyingColorB) {
            return contrastRatio(underlyingColorA, underlyingColorB);
        });
    });
}"""
new_cr = """double contrastRatio(const Color& colorA, const Color& colorB)
{
    return contrastRatio(relativeLuminance(colorA), relativeLuminance(colorB));
}"""
if old_cr in s:
    open(p, "w").write(s.replace(old_cr, new_cr, 1))

# 14. EdenOS CPU limits, as in build-jsc-upstream.sh: arm64 EL0 traps MRS CNTVCT_EL0; x86_64 may lack AVX
p = os.path.join(wk, "Source/WTF/wtf/UnbarrieredMonotonicTime.h")
s = open(p).read()
old_mt = "#if OS(DARWIN) && CPU(ARM64)\n#define USE_HARDWARE_UNBARRIERED_MONOTONIC_TIME 1"
if old_mt in s:
    open(p, "w").write(s.replace(old_mt, old_mt.replace("#if OS", "#if 0 && OS"), 1))

p = os.path.join(wk, "Source/JavaScriptCore/assembler/MacroAssemblerX86_64.cpp")
s = open(p).read()
old_probe = """#if OS(DARWIN)
            s_avxCheckState = CPUIDCheckState::Set;
#else
            s_avxCheckState = (cpuid[2] & (1 << 28)) ? CPUIDCheckState::Set : CPUIDCheckState::Clear;
#endif"""
new_probe = """            s_avxCheckState = ((cpuid[2] & (1 << 28)) && (cpuid[2] & (1 << 27))) ? CPUIDCheckState::Set : CPUIDCheckState::Clear;"""
if old_probe in s:
    open(p, "w").write(s.replace(old_probe, new_probe, 1))
PYEOF
}
# wpe-recipe-end

fixup_macho() {
    _bin="$1"
    _want_dir="$2"
    _stage="$3"
    _is_exec="${4:-0}"

    chmod 755 "$_bin"
    if [ "$_is_exec" -eq 0 ]; then
        _base_bin=$(basename "$_bin")
        _cur_id=$(otool -D "$_bin" | tail -n 1)
        _soname=$(basename "$_cur_id")
        case "$_soname" in
            *.dylib) ;;
            *) _soname="$_base_bin" ;;
        esac
        install_name_tool -id "${_want_dir}/${_soname}" "$_bin"
    fi

    for _dep in $(otool -L "$_bin" | tail -n +2 | awk '{print $1}'); do
        case "$_dep" in
            *WPEWebKit-2.0.framework*)
                install_name_tool -change "$_dep" "/usr/lib/libWPEWebKit-2.0.dylib" "$_bin"
                ;;
            *WPEPlatform-2.0.framework*)
                install_name_tool -change "$_dep" "/usr/lib/libWPEPlatform-2.0.dylib" "$_bin"
                ;;
            @rpath/*|"$_stage"/lib/*|"$BUILD_ROOT"/*)
                install_name_tool -change "$_dep" "/usr/lib/$(basename "$_dep")" "$_bin"
                ;;
        esac
    done

    for _rp in $(otool -l "$_bin" | awk '/cmd LC_RPATH/{f=1;next} f&&/path /{print $2;f=0}' || true); do
        install_name_tool -delete_rpath "$_rp" "$_bin" 2>/dev/null || true
    done

    codesign -s - -f "$_bin" >/dev/null 2>&1 || true
}

build_extra_deps_arch() {
    _arch="$1"
    _clang_arch="$2"
    _min_ver="$3"
    _extra_cflags="$4"
    _host_triplet="$5"

    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"
    _work="$DEPS_ROOT/build-wpe-extra-$_arch"
    _sysroot_pc="$DEPS_ROOT/sysroot-pc-$_arch"
    _cross_file="$DEPS_ROOT/build-$_arch/meson-cross.ini"

    mkdir -p "$_work" "$_stage/lib/pkgconfig" "$_stage/include"

    # Ensure libxml-2.0.pc uses -L -lxml2 for Autotools libtool compatibility
    cat > "$_sysroot_pc/libxml-2.0.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=$HOST_SDK/usr/include/libxml2
Name: libXML
Description: EdenOS sysroot libxml2
Version: 2.9.13
Libs: -L\${libdir} -lxml2
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/libwebp.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: libwebp
Description: EdenOS sysroot libwebp
Version: 1.6.0
Libs: \${libdir}/libwebp.7.dylib \${libdir}/libsharpyuv.0.dylib
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/libwebpdemux.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: libwebpdemux
Description: EdenOS sysroot libwebpdemux
Version: 1.6.0
Requires: libwebp
Libs: \${libdir}/libwebpdemux.2.dylib
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/libwebpmux.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: libwebpmux
Description: EdenOS sysroot libwebpmux
Version: 1.6.0
Requires: libwebp
Libs: \${libdir}/libwebpmux.3.dylib
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/lcms2.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: lcms2
Description: EdenOS sysroot lcms2
Version: 2.17
Libs: \${libdir}/liblcms2.2.dylib
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/icu-uc.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: icu-uc
Description: EdenOS sysroot ICU
Version: 78.3
Libs: \${libdir}/libicucore.A.dylib
Cflags: -I\${includedir}
EOF
    cat > "$_sysroot_pc/icu-i18n.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: icu-i18n
Description: EdenOS sysroot ICU i18n
Version: 78.3
Requires: icu-uc
Libs: \${libdir}/libicucore.A.dylib
Cflags: -I\${includedir}
EOF

    export PKG_CONFIG_LIBDIR="$_stage/lib/pkgconfig:$_sysroot_pc"
    unset PKG_CONFIG_PATH || true

    _cc_flags="-arch $_clang_arch $_extra_cflags -mmacosx-version-min=$_min_ver -isysroot $HOST_SDK -I$_stage/include -I$_sysroot/usr/include -O2"
    _ld_flags="-arch $_clang_arch -mmacosx-version-min=$_min_ver -isysroot $HOST_SDK -L$_stage/lib -L$_sysroot/usr/lib -Wl,-headerpad_max_install_names"

    # 1. libpng 1.6.47
    if [ ! -f "$_stage/lib/libpng16.16.dylib" ]; then
        echo "=== [$_arch] dep 1/9: libpng 1.6.47 ==="
        cmake -S "$DEPS_ROOT/src/libpng-1.6.47" -B "$_work/libpng" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_SYSTEM_NAME=Darwin \
            -DCMAKE_SYSTEM_PROCESSOR="$_clang_arch" \
            -DCMAKE_OSX_ARCHITECTURES="$_clang_arch" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET="$_min_ver" \
            -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
            -DCMAKE_C_COMPILER=/usr/bin/clang \
            -DCMAKE_C_COMPILER_LAUNCHER="$CCACHE" \
            -DCMAKE_C_FLAGS="-arch $_clang_arch $_extra_cflags -O2" \
            -DZLIB_LIBRARY="$_sysroot/usr/lib/libz.1.dylib" \
            -DZLIB_INCLUDE_DIR="$HOST_SDK/usr/include" \
            -DCMAKE_INSTALL_PREFIX="$_stage" \
            -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
            -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON \
            -DPNG_SHARED=ON -DPNG_STATIC=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF \
            -DPNG_HARDWARE_OPTIMIZATIONS=OFF
        ninja -C "$_work/libpng" -j"$JOBS"
        ninja -C "$_work/libpng" install
    fi

    # 2. FreeType 2.14.3 (in-tree Frameworks/Onyx2D/freetype)
    if [ ! -f "$_stage/lib/libfreetype.6.dylib" ]; then
        echo "=== [$_arch] dep 2/9: FreeType 2.14.3 (in-tree Onyx2D) ==="
        cmake -S "$ROOT/Frameworks/Onyx2D/freetype" -B "$_work/freetype" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_SYSTEM_NAME=Darwin \
            -DCMAKE_SYSTEM_PROCESSOR="$_clang_arch" \
            -DCMAKE_OSX_ARCHITECTURES="$_clang_arch" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET="$_min_ver" \
            -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
            -DCMAKE_C_COMPILER=/usr/bin/clang \
            -DCMAKE_C_COMPILER_LAUNCHER="$CCACHE" \
            -DCMAKE_C_FLAGS="-arch $_clang_arch $_extra_cflags -O2" \
            -DZLIB_LIBRARY="$_sysroot/usr/lib/libz.1.dylib" \
            -DZLIB_INCLUDE_DIR="$HOST_SDK/usr/include" \
            -DPNG_LIBRARY="$_stage/lib/libpng16.16.dylib" \
            -DPNG_PNG_INCLUDE_DIR="$_stage/include" \
            -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_HARFBUZZ=ON \
            -DFT_REQUIRE_ZLIB=ON -DFT_REQUIRE_PNG=ON \
            -DBUILD_SHARED_LIBS=ON \
            -DCMAKE_INSTALL_PREFIX="$_stage" \
            -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
            -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON
        ninja -C "$_work/freetype" -j"$JOBS"
        ninja -C "$_work/freetype" install
    fi

    # 3. HarfBuzz-ICU 14.4.0 (in-tree Libraries/HarfBuzz/src/hb-icu.cc)
    if [ ! -f "$_stage/lib/libharfbuzz-icu.a" ] || nm -u "$_stage/lib/libharfbuzz-icu.a" 2>/dev/null | grep -q '_74$'; then
        echo "=== [$_arch] dep 3/9: HarfBuzz-ICU 14.4.0 (in-tree) ==="
        mkdir -p "$_work/hb-icu" "$_stage/include/harfbuzz"
        cp -f "$ROOT/Libraries/HarfBuzz/src/hb-icu.h" "$_stage/include/harfbuzz/hb-icu.h"
        /usr/bin/clang++ $_cc_flags -std=c++17 -fno-exceptions -fno-rtti -fPIC \
            -DHAVE_ICU=1 -DU_DISABLE_RENAMING=1 -I"$ROOT/Libraries/HarfBuzz/src" \
            -c "$ROOT/Libraries/HarfBuzz/src/hb-icu.cc" -o "$_work/hb-icu/hb-icu.o"
        /usr/bin/ar rcs "$_stage/lib/libharfbuzz-icu.a" "$_work/hb-icu/hb-icu.o"
        cat > "$_stage/lib/pkgconfig/harfbuzz.pc" <<EOF
prefix=$_sysroot/usr
libdir=\${prefix}/lib
includedir=\${prefix}/include/harfbuzz
Name: harfbuzz
Description: EdenOS in-tree HarfBuzz
Version: 14.4.0
Libs: \${libdir}/libharfbuzz.a
Cflags: -I\${includedir}
EOF
        cat > "$_stage/lib/pkgconfig/harfbuzz-icu.pc" <<EOF
prefix=\${pcfiledir}/../..
libdir=\${prefix}/lib
includedir=\${prefix}/include/harfbuzz
Name: harfbuzz-icu
Description: EdenOS in-tree HarfBuzz ICU
Version: 14.4.0
Requires: harfbuzz icu-uc
Libs: \${libdir}/libharfbuzz-icu.a
Cflags: -I\${includedir} -I$_sysroot/usr/include/harfbuzz
EOF
    fi

    # 4. fontconfig 2.15.0 (libxml2 backend)
    if [ ! -f "$_stage/lib/libfontconfig.1.dylib" ]; then
        echo "=== [$_arch] dep 4/9: fontconfig 2.15.0 ==="
        rm -rf "$_work/fontconfig" && mkdir -p "$_work/fontconfig"
        (
            cd "$_work/fontconfig"
            "$DEPS_ROOT/src/fontconfig-2.15.0/configure" \
                --host="$_host_triplet" \
                --prefix="$_stage" \
                --enable-shared --disable-static \
                --enable-libxml2 --disable-docs --disable-nls --disable-cache-build \
                --with-default-fonts=/System/Library/Fonts \
                CC="/usr/bin/clang" CFLAGS="$_cc_flags" LDFLAGS="$_ld_flags" \
                PKG_CONFIG="$PKG_CONFIG_BIN"
            make -j"$JOBS" -C src
            make -C src install
            make install-pkgconfigDATA install-data-local || true
            mkdir -p "$_stage/include/fontconfig"
            cp -f "$DEPS_ROOT/src/fontconfig-2.15.0/fontconfig/"*.h "$_stage/include/fontconfig/"
        )
    fi

    # 5. libepoxy 1.5.10 (with Mesa Khronos EGL/KHR headers)
    if [ ! -f "$_stage/lib/libepoxy.0.dylib" ]; then
        echo "=== [$_arch] dep 5/9: libepoxy 1.5.10 ==="
        mkdir -p "$_stage/include"
        cp -R "$THIRD_PARTY/mesa-24.3.4/include/EGL" "$_stage/include/"
        cp -R "$THIRD_PARTY/mesa-24.3.4/include/KHR" "$_stage/include/"
        cp -R "$THIRD_PARTY/mesa-24.3.4/include/GLES2" "$_stage/include/"
        cp -R "$THIRD_PARTY/mesa-24.3.4/include/GLES3" "$_stage/include/"
        /usr/bin/python3 - "$_stage/include/EGL/eglplatform.h" << 'PYEOF'
import sys
p = sys.argv[1]
s = open(p).read()
s2 = s.replace("typedef int   EGLNativeDisplayType;", "typedef void *EGLNativeDisplayType;")
if s2 != s:
    open(p, "w").write(s2)
PYEOF
        cat > "$_sysroot_pc/egl.pc" <<EOF
prefix=$_stage
includedir=\${prefix}/include
Name: egl
Description: Khronos EGL headers
Version: 1.5
Cflags: -I\${includedir} -DEGL_NO_X11
EOF
        rm -rf "$_work/libepoxy"
        run_meson setup "$_work/libepoxy" "$DEPS_ROOT/src/libepoxy-1.5.10" \
            --cross-file "$_cross_file" \
            --prefix="$_stage" --libdir=lib --buildtype=release \
            --default-library=shared \
            -Degl=yes -Dglx=no -Dx11=false -Ddocs=false -Dtests=false
        ninja -C "$_work/libepoxy" -j"$JOBS"
        ninja -C "$_work/libepoxy" install
    fi

    # 6. libgpg-error 1.51
    if [ ! -f "$_stage/lib/libgpg-error.0.dylib" ]; then
        echo "=== [$_arch] dep 6/9: libgpg-error 1.51 ==="
        rm -rf "$_work/libgpg-error" && mkdir -p "$_work/libgpg-error"
        (
            cd "$_work/libgpg-error"
            "$DEPS_ROOT/src/libgpg-error-1.51/configure" \
                --host="$_host_triplet" \
                --prefix="$_stage" \
                --enable-shared --disable-static \
                --disable-nls --disable-doc --disable-tests \
                CC="/usr/bin/clang" CFLAGS="$_cc_flags" LDFLAGS="$_ld_flags"
            make -j"$JOBS"
            make install
        )
    fi

    # 7. libgcrypt 1.11.0
    if [ ! -f "$_stage/lib/libgcrypt.20.dylib" ]; then
        echo "=== [$_arch] dep 7/9: libgcrypt 1.11.0 ==="
        rm -rf "$_work/libgcrypt" && mkdir -p "$_work/libgcrypt"
        _gcrypt_extra=""
        [ "$_arch" = "amd64" ] && _gcrypt_extra="--disable-asm"
        (
            cd "$_work/libgcrypt"
            "$DEPS_ROOT/src/libgcrypt-1.11.0/configure" \
                --host="$_host_triplet" \
                --prefix="$_stage" \
                --with-libgpg-error-prefix="$_stage" \
                --enable-shared --disable-static \
                --disable-doc $_gcrypt_extra \
                CC="/usr/bin/clang" CFLAGS="$_cc_flags" LDFLAGS="$_ld_flags"
            make -j"$JOBS"
            make install
        )
    fi

    # 8. libtasn1 4.20.0
    if [ ! -f "$_stage/lib/libtasn1.6.dylib" ]; then
        echo "=== [$_arch] dep 8/9: libtasn1 4.20.0 ==="
        rm -rf "$_work/libtasn1" && mkdir -p "$_work/libtasn1"
        (
            cd "$_work/libtasn1"
            "$DEPS_ROOT/src/libtasn1-4.20.0/configure" \
                --host="$_host_triplet" \
                --prefix="$_stage" \
                --enable-shared --disable-static \
                --disable-doc \
                CC="/usr/bin/clang" CFLAGS="$_cc_flags" LDFLAGS="$_ld_flags"
            make -j"$JOBS"
            make install
        )
    fi

    # 9. libxkbcommon 1.7.0
    if [ ! -f "$_stage/lib/libxkbcommon.0.dylib" ]; then
        echo "=== [$_arch] dep 9/9: libxkbcommon 1.7.0 ==="
        rm -rf "$_work/libxkbcommon"
        run_meson setup "$_work/libxkbcommon" "$DEPS_ROOT/src/libxkbcommon-xkbcommon-1.7.0" \
            --cross-file "$_cross_file" \
            --prefix="$_stage" --libdir=lib --buildtype=release \
            --default-library=shared \
            -Denable-x11=false -Denable-wayland=false -Denable-docs=false \
            -Denable-xkbregistry=false -Denable-tools=false
        ninja -C "$_work/libxkbcommon" -j"$JOBS" libxkbcommon.0.dylib
        run_meson install -C "$_work/libxkbcommon" --no-rebuild
    fi

    # Stage & verify all 9 extra deps
    for _d in "$_stage"/lib/libpng16*.dylib "$_stage"/lib/libfreetype*.dylib \
              "$_stage"/lib/libfontconfig*.dylib "$_stage"/lib/libepoxy*.dylib \
              "$_stage"/lib/libgpg-error*.dylib "$_stage"/lib/libgcrypt*.dylib \
              "$_stage"/lib/libtasn1*.dylib "$_stage"/lib/libxkbcommon*.dylib; do
        [ -e "$_d" ] || continue
        _base=$(basename "$_d")
        if [ -L "$_d" ]; then
            cp -a "$_d" "$_sysroot/usr/lib/$_base"
        else
            fixup_macho "$_d" "/usr/lib" "$_stage" 0
            cp -f "$_d" "$_sysroot/usr/lib/$_base"
            sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_sysroot/usr/lib/$_base"
        fi
    done
}

# Archive name for the current recipe: patches, configure flags and arch flags.
prebuilt_name() {
    _key=$({
        sed -n '/^# wpe-recipe-begin/,/^# wpe-recipe-end/p' "$ROOT/tools/build-wpewebkit.sh"
        echo "$_clang_arch|$_min_ver|$_extra_cflags|$_wk_arch_cmake|$_wk_arch_defines"
    })
    prebuilt_pkg_name wpewebkit "${WEBKIT_TAG#wpewebkit-}" "$1" "$(prebuilt_recipe_hash "$_key")"
}

# Restore a cached engine build into the stage and sysroot; fails if none is usable.
restore_prebuilt() {
    _tmp="$BUILD_ROOT/.wpe-restore-$_arch.$$"
    rm -rf "$_tmp"
    mkdir -p "$_tmp" "$_sysroot/usr/lib" "$_sysroot/usr/libexec" || return 1
    if prebuilt_try_restore "$_pkg" "$_tmp" &&
        cp -R "$_tmp/stage/" "$_stage/" &&
        cp -R "$_tmp/libexec/" "$_sysroot/usr/libexec/" &&
        cp -f "$_stage/lib/libWPEWebKit-2.0.dylib" "$_sysroot/usr/lib/libWPEWebKit-2.0.dylib"; then
        rm -rf "$_tmp"
        return 0
    fi
    rm -rf "$_tmp"
    return 1
}

pack_prebuilt() {
    _tmp="$BUILD_ROOT/.wpe-pack-$_arch.$$"
    rm -rf "$_tmp"
    mkdir -p "$_tmp/stage/lib" "$_tmp/stage/include" "$_tmp/libexec"
    cp -f "$_stage/lib/libWPEWebKit-2.0.dylib" "$_tmp/stage/lib/"
    cp -R "$_stage/include/wpe-webkit-2.0" "$_stage/include/wpe-platform-2.0" "$_tmp/stage/include/"
    cp -R "$_sysroot/usr/libexec/wpe-webkit-2.0" "$_tmp/libexec/"
    prebuilt_pack "$_pkg" "$_tmp"
    rm -rf "$_tmp"
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _clang_arch="arm64"
        _min_ver="11.0"
        _extra_cflags=""
        _host_triplet="aarch64-apple-darwin"
        _wk_arch_cmake=""
        _wk_arch_defines=""
    else
        _clang_arch="x86_64"
        _min_ver="10.15"
        _extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _host_triplet="x86_64-apple-darwin"
        _wk_arch_cmake="-DEDEN_DISABLE_X86_AVX=ON -DENABLE_WEBASSEMBLY=ON"
        _wk_arch_defines="-DEDEN_DISABLE_X86_AVX=1 -DSIMDUTF_IMPLEMENTATION_HASWELL=0 -DSIMDUTF_IMPLEMENTATION_ICELAKE=0"
    fi

    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"
    _sysroot_pc="$DEPS_ROOT/sysroot-pc-$_arch"

    if [ ! -f "$_sysroot/usr/lib/libsoup-3.0.0.dylib" ]; then
        echo "=== [$_arch] Building P8-WEB-2a deps first ==="
        bash "$ROOT/tools/build-wpewebkit-deps.sh" --arch "$_arch"
    fi

    build_extra_deps_arch "$_arch" "$_clang_arch" "$_min_ver" "$_extra_cflags" "$_host_triplet"

    _pkg=$(prebuilt_name "$_arch")
    _built=0
    if ! restore_prebuilt; then
    _built=1
    ensure_webkit_source
    _work="$BUILD_ROOT/wpewebkit-$_arch/build"
    if [ "$DO_CLEAN" -eq 1 ]; then
        rm -rf "$_work"
    fi
    mkdir -p "$_work"

    export PKG_CONFIG_LIBDIR="$_stage/lib/pkgconfig:$_sysroot_pc"
    unset PKG_CONFIG_PATH || true

    _ignore_prefixes="/usr/local"
    [ -n "$BREW_PREFIX" ] && _ignore_prefixes="$BREW_PREFIX;$_ignore_prefixes"

    echo "=== [$_arch] Configuring WPE WebKit 2.54.5 ==="
# wpe-recipe-begin
    cmake -S "$WEBKIT_SRC" -B "$_work" -G Ninja \
        -DPORT=WPE \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$_clang_arch" \
        -DCMAKE_OSX_ARCHITECTURES="$_clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$_min_ver" \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_PREFIX_PATH="$_stage;$_sysroot/usr" \
        -DCMAKE_IGNORE_PREFIX_PATH="$_ignore_prefixes" \
        -DCMAKE_FIND_FRAMEWORK=NEVER \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
        -DCMAKE_C_COMPILER_LAUNCHER="$CCACHE" \
        -DCMAKE_CXX_COMPILER_LAUNCHER="$CCACHE" \
        -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON \
        -DPython_EXECUTABLE=/usr/bin/python3 \
        -DGLIB_COMPILE_RESOURCES_EXECUTABLE="$GLIB_COMPILE_RESOURCES_BIN" \
        -DCMAKE_INSTALL_PREFIX="/usr" \
        -DCMAKE_INSTALL_LIBEXECDIR="/usr/libexec" \
        -DLIBEXEC_INSTALL_DIR="/usr/libexec/wpe-webkit-2.0" \
        $_wk_arch_cmake \
        -DCMAKE_C_FLAGS="-arch $_clang_arch $_extra_cflags $_wk_arch_defines -I$_work -F$_work -I$_stage/include -I$_sysroot/usr/include -DEGL_NO_X11 -DU_DISABLE_RENAMING=1" \
        -DCMAKE_CXX_FLAGS="-arch $_clang_arch $_extra_cflags $_wk_arch_defines -I$_work -F$_work -I$_stage/include -I$_sysroot/usr/include -DEGL_NO_X11 -DU_DISABLE_RENAMING=1" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$_stage/lib -L$_sysroot/usr/lib -Wl,-headerpad_max_install_names" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$_stage/lib -L$_sysroot/usr/lib -Wl,-headerpad_max_install_names" \
        -DJPEG_LIBRARY="$_sysroot/usr/lib/libjpeg.a" \
        -DJPEG_INCLUDE_DIR="$_sysroot/usr/include" \
        -DPNG_LIBRARY="$_stage/lib/libpng16.16.dylib" \
        -DPNG_PNG_INCLUDE_DIR="$_stage/include" \
        -DZLIB_LIBRARY="$_sysroot/usr/lib/libz.1.dylib" \
        -DZLIB_INCLUDE_DIR="$HOST_SDK/usr/include" \
        -DSQLITE_LIBRARIES="$_sysroot/usr/lib/libsqlite3.dylib" \
        -DSQLITE_INCLUDE_DIR="$HOST_SDK/usr/include" \
        -DICU_INCLUDE_DIRS="$_sysroot/usr/include" \
        -DICU_UC_LIBRARY="$_sysroot/usr/lib/libicucore.A.dylib" \
        -DICU_I18N_LIBRARY="$_sysroot/usr/lib/libicucore.A.dylib" \
        -DICU_DATA_LIBRARY="$_sysroot/usr/lib/libicucore.A.dylib" \
        -DUSE_ATK=OFF \
        -DUSE_LIBHYPHEN=OFF \
        -DUSE_GBM=OFF \
        -DUSE_LIBDRM=OFF \
        -DUSE_SPIEL=OFF \
        -DENABLE_XSLT=OFF \
        -DENABLE_SPELLCHECK=OFF \
        -DENABLE_WEBDRIVER=OFF \
        -DENABLE_WEBGPU=OFF \
        -DENABLE_WEBXR=OFF \
        -DENABLE_WPE_1_1_API=OFF \
        -DENABLE_WPE_LEGACY_API=OFF \
        -DENABLE_BUBBLEWRAP_SANDBOX=OFF \
        -DENABLE_VIDEO=OFF \
        -DENABLE_WEB_AUDIO=OFF \
        -DENABLE_WEBGL=OFF \
        -DENABLE_GAMEPAD=OFF \
        -DENABLE_JOURNALD_LOG=OFF \
        -DUSE_GSTREAMER=OFF \
        -DENABLE_WEB_CODECS=OFF \
        -DENABLE_WEBINSPECTORUI=OFF \
        -DUSE_SKIA_OPENTYPE_SVG=OFF \
        -DUSE_AVIF=OFF \
        -DUSE_LCMS=ON \
        -DENABLE_WPE_PLATFORM=ON \
        -DENABLE_WPE_PLATFORM_HEADLESS=ON \
        -DENABLE_WPE_PLATFORM_DRM=OFF \
        -DENABLE_WPE_PLATFORM_WAYLAND=OFF \
        -DENABLE_DOCUMENTATION=OFF \
        -DENABLE_INTROSPECTION=OFF \
        -DENABLE_MINIBROWSER=OFF \
        -DUSE_LIBBACKTRACE=OFF \
        -DUSE_SYSTEMD=OFF \
        -DUSE_SYSPROF_CAPTURE=OFF \
        -DENABLE_SPEECH_SYNTHESIS=OFF \
        -DUSE_JPEGXL=OFF \
        -DUSE_WOFF2=OFF \
        -DENABLE_PDFJS=OFF
# wpe-recipe-end

    echo "=== [$_arch] Building WPE WebKit 2.54.5 (WebKit, WPEPlatform, WebProcess, NetworkProcess) ==="
    ninja -C "$_work" -j"$JOBS" WebKit WPEPlatform WebProcess NetworkProcess

    echo "=== [$_arch] Staging WPE WebKit 2.54.5 binaries & headers ==="
    mkdir -p "$_sysroot/usr/lib" "$_sysroot/usr/libexec/wpe-webkit-2.0" \
             "$_stage/lib" "$_stage/include/wpe-webkit-2.0/wpe" "$_stage/include/wpe-platform-2.0/wpe"

    # Locate built library and executables (CMake on Darwin emits .framework bundle; WPEPlatform is bundled inside WPEWebKit-2.0)
    _wk_lib=$(find "$_work/lib" -maxdepth 4 \( -name 'libWPEWebKit-2.0*.dylib' -o -name 'WPEWebKit-2.0' \) -type f | head -n 1)
    [ -n "$_wk_lib" ] || { echo "error: libWPEWebKit-2.0.dylib not found in $_work/lib" >&2; exit 1; }

    cp -f "$_wk_lib" "$_stage/lib/libWPEWebKit-2.0.dylib"
    fixup_macho "$_stage/lib/libWPEWebKit-2.0.dylib" "/usr/lib" "$_stage" 0
    cp -f "$_stage/lib/libWPEWebKit-2.0.dylib" "$_sysroot/usr/lib/libWPEWebKit-2.0.dylib"

    for _exe in WPEWebProcess WPENetworkProcess; do
        _src_exe="$_work/bin/$_exe"
        [ -f "$_src_exe" ] || { echo "error: $_src_exe not found" >&2; exit 1; }
        cp -f "$_src_exe" "$_sysroot/usr/libexec/wpe-webkit-2.0/$_exe"
        fixup_macho "$_sysroot/usr/libexec/wpe-webkit-2.0/$_exe" "/usr/libexec/wpe-webkit-2.0" "$_stage" 1
    done

    # Stage public headers
    mkdir -p "$_stage/include/wpe-webkit-2.0/jsc"
    cp -f "$WEBKIT_SRC/Source/WebKit/UIProcess/API/wpe/"*.h "$_stage/include/wpe-webkit-2.0/wpe/" 2>/dev/null || true
    cp -f "$_work/DerivedSources/WebKit/wpe/"*.h "$_stage/include/wpe-webkit-2.0/wpe/"
    cp -f "$WEBKIT_SRC/Source/WebKit/WPEPlatform/wpe/"*.h "$_stage/include/wpe-platform-2.0/wpe/"
    cp -f "$_work/DerivedSources/WPEPlatform/wpe/"*.h "$_stage/include/wpe-platform-2.0/wpe/"
    cp -f "$_work/JavaScriptCoreGLib/DerivedSources/jsc/"*.h "$_stage/include/wpe-webkit-2.0/jsc/"
    cp -f "$WEBKIT_SRC/Source/JavaScriptCore/API/glib/JSCAutocleanups.h" "$_stage/include/wpe-webkit-2.0/jsc/" 2>/dev/null || true
    cp -f "$WEBKIT_SRC/Source/JavaScriptCore/API/glib/JSCOptions.h" "$_stage/include/wpe-webkit-2.0/jsc/" 2>/dev/null || true

    fi # restore_prebuilt

    echo "=== [$_arch] Building WPEPlatform-Eden (libWPEPlatformEden.dylib) ==="
    mkdir -p "$_stage/include/wpe-platform-2.0/wpe"
    cp -f "$EDEN_PLAT_SRC/"*.h "$_stage/include/wpe-platform-2.0/wpe/"
    /usr/bin/clang -arch "$_clang_arch" $_extra_cflags -mmacosx-version-min="$_min_ver" \
        -isysroot "$HOST_SDK" -O2 -fPIC -dynamiclib \
        -install_name "/usr/lib/libWPEPlatformEden.dylib" \
        -Wl,-headerpad_max_install_names \
        -I"$_stage/include/wpe-platform-2.0" \
        -I"$_stage/include/glib-2.0" \
        -I"$_stage/lib/glib-2.0/include" \
        -I"$_stage/include/gio-unix-2.0" \
        -I"$_stage/include" \
        -I"$ROOT/Frameworks" \
        -o "$_stage/lib/libWPEPlatformEden.dylib" \
        "$EDEN_PLAT_SRC/WPEBufferIOSurface.c" \
        "$EDEN_PLAT_SRC/WPEViewEden.c" \
        "$EDEN_PLAT_SRC/WPEDisplayEden.c" \
        "$_sysroot/usr/lib/libWPEWebKit-2.0.dylib" \
        "$_sysroot/usr/lib/libgio-2.0.0.dylib" \
        "$_sysroot/usr/lib/libgobject-2.0.0.dylib" \
        "$_sysroot/usr/lib/libglib-2.0.0.dylib" \
        -framework IOSurface -framework CoreFoundation
    fixup_macho "$_stage/lib/libWPEPlatformEden.dylib" "/usr/lib" "$_stage" 0
    cp -f "$_stage/lib/libWPEPlatformEden.dylib" "$_sysroot/usr/lib/libWPEPlatformEden.dylib"

    # Relocatable pkg-config files (zero /opt/homebrew leaks)
    cat > "$_stage/lib/pkgconfig/wpe-platform-2.0.pc" <<'EOF'
prefix=${pcfiledir}/../..
libdir=${prefix}/lib
includedir=${prefix}/include/wpe-platform-2.0

Name: WPEPlatform
Description: WPE WebKit 2.54.5 Platform Library (bundled in libWPEWebKit-2.0)
Version: 2.54.5
Requires: glib-2.0 gobject-2.0 gio-2.0
Libs: -L${libdir} -lWPEWebKit-2.0
Cflags: -I${includedir}
EOF

    cat > "$_stage/lib/pkgconfig/wpe-platform-eden-2.0.pc" <<'EOF'
prefix=${pcfiledir}/../..
libdir=${prefix}/lib
includedir=${prefix}/include/wpe-platform-2.0

Name: WPEPlatformEden
Description: EdenOS 2x Retina IOSurface backend for WPEPlatform
Version: 2.54.5
Requires: wpe-platform-2.0 glib-2.0 gobject-2.0 gio-2.0
Libs: -L${libdir} -lWPEPlatformEden -framework IOSurface -framework CoreFoundation
Cflags: -I${includedir}
EOF

    cat > "$_stage/lib/pkgconfig/wpe-webkit-2.0.pc" <<'EOF'
prefix=${pcfiledir}/../..
libdir=${prefix}/lib
includedir=${prefix}/include/wpe-webkit-2.0

Name: WPEWebKit
Description: WPE WebKit 2.54.5 Engine
Version: 2.54.5
Requires: glib-2.0 gobject-2.0 gio-2.0 libsoup-3.0 wpe-platform-2.0
Libs: -L${libdir} -lWPEWebKit-2.0
Cflags: -I${includedir}
EOF

    echo "=== [$_arch] Running verify-bin.sh on all staged WPE WebKit binaries ==="
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" \
        "$_sysroot/usr/lib/libWPEWebKit-2.0.dylib" \
        "$_sysroot/usr/lib/libWPEPlatformEden.dylib" \
        "$_sysroot/usr/libexec/wpe-webkit-2.0/WPEWebProcess" \
        "$_sysroot/usr/libexec/wpe-webkit-2.0/WPENetworkProcess"

    if [ "$_built" -eq 1 ]; then
        pack_prebuilt
    fi

    echo "=== [$_arch] WPE WebKit 2.54.5 + WPEPlatform-Eden build & verification PASS ==="
}

ensure_dep_sources
for _a in $ARCHES; do
    build_arch "$_a"
done
