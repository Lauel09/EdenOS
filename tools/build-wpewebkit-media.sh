#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-wpewebkit-media.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for the minimal LGPL-2.1 GStreamer 1.24.12 media stack + EdenOS
# MPL-2.0 GStreamer plugins (gst-edenaudio, gst-edenvideo):
#   - gstreamer 1.24.12        (LGPL-2.1, core + coreelements)
#   - gst-plugins-base 1.24.12 (LGPL-2.1, audio/video/pbutils/app + opus/testsrc)
#   - gst-plugins-good 1.24.12 (LGPL-2.1, isomp4/matroska/audioparsers/autodetect)
#   - gst-libav 1.24.12        (LGPL-2.1, links sysroot P8-MEDIA-3 FFmpeg n7.1.2)
#   - gst-edenaudio            (MPL-2.0, AudioToolbox/AudioQueue -> coreaudiod)
#   - gst-edenvideo            (MPL-2.0, BGRA -> global IOSurface)
#
# Strictly NO gst-plugins-ugly, NO GPL/AGPL, ZERO duplicate vendoring.
# Verified builds are cached in ../build/prebuilt-cache/wpe-media-*.tar.zst + .sha256.
#
# Usage:
#   bash tools/build-wpewebkit-media.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi

_pre_path=""
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/opt/bison/bin" ] && _pre_path="${_pre_path:+$_pre_path:}$BREW_PREFIX/opt/bison/bin"
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/opt/flex/bin" ] && _pre_path="${_pre_path:+$_pre_path:}$BREW_PREFIX/opt/flex/bin"
_post_path="/usr/bin:/bin:/usr/sbin:/sbin"
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _post_path="$_post_path:$BREW_PREFIX/bin"
[ -d /usr/local/bin ] && _post_path="$_post_path:/usr/local/bin"
export PATH="${_pre_path:+$_pre_path:}$_post_path"

CCACHE=$(command -v ccache 2>/dev/null || true)
PKG_CONFIG_BIN=$(command -v pkg-config 2>/dev/null || true)
[ -n "$PKG_CONFIG_BIN" ] || { echo "FAIL: pkg-config not found in PATH" >&2; exit 1; }

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
DEPS_ROOT="$THIRD_PARTY/wpe-deps"
. "$ROOT/tools/lib/prebuilt-cache.sh"
PLUGINS_SRC="$ROOT/Libraries/WebKitEngine/media-plugins"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
export CCACHE_DIR="${CCACHE_DIR:-$BUILD_ROOT/ccache}"

GST_VER="1.24.12"
GST_BASE_URL="https://gstreamer.freedesktop.org/src"

ARCH_MODE="both"
DO_CLEAN=0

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
            DO_CLEAN=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        -h|--help)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]"
            exit 0
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

if [ -d "$THIRD_PARTY/.mesa-pylib/mesonbuild" ]; then
    export PYTHONPATH="$THIRD_PARTY/.mesa-pylib${PYTHONPATH:+:$PYTHONPATH}"
fi

run_meson() {
    if command -v meson >/dev/null 2>&1; then
        meson "$@"
    elif [ -d "$THIRD_PARTY/.mesa-pylib/mesonbuild" ]; then
        /usr/bin/python3 -m mesonbuild.mesonmain "$@"
    else
        echo "FAIL: meson not found in PATH or $THIRD_PARTY/.mesa-pylib" >&2
        exit 1
    fi
}

fetch_tar() {
    _name="$1"
    _url="$2"
    _file="$3"
    _dst="$DEPS_ROOT/tarballs/$_file"
    if [ ! -f "$_dst" ]; then
        echo "[fetch] $_name from $_url"
        curl -fL --retry 3 -o "$_dst.tmp" "$_url"
        mv "$_dst.tmp" "$_dst"
    else
        echo "[fetch] Using cached $_file"
    fi
}

# wpe-media-recipe-begin
fetch_and_patch_sources() {
    mkdir -p "$DEPS_ROOT/tarballs" "$DEPS_ROOT/src"

    for _mod in gstreamer gst-plugins-base gst-plugins-good gst-libav; do
        _tar="${_mod}-${GST_VER}.tar.xz"
        fetch_tar "${_mod}-${GST_VER}" "${GST_BASE_URL}/${_mod}/${_tar}" "$_tar"
        if [ ! -d "$DEPS_ROOT/src/${_mod}-${GST_VER}" ]; then
            tar -xJf "$DEPS_ROOT/tarballs/$_tar" -C "$DEPS_ROOT/src"
        fi
    done

    # Idempotent patch on gstreamer: keep libgstreamer pure POSIX/BSD without
    # pulling Cocoa.framework into headless worker processes (keep gstmacos.h
    # header installed because gst/gst.h includes it on __APPLE__).
    /usr/bin/python3 - "$DEPS_ROOT/src/gstreamer-${GST_VER}/gst/meson.build" << 'PYEOF'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
s = s.replace(
    "if false and host_system == 'darwin' # EdenOS: pure POSIX/BSD libgstreamer\n  gst_headers += 'gstmacos.h'\n  gst_sources += 'gstmacos.m'",
    "if host_system == 'darwin'\n  gst_headers += 'gstmacos.h'\n  # EdenOS: omit gstmacos.m so libgstreamer stays pure POSIX/BSD",
    1,
)
s = s.replace(
    "if host_system == 'darwin'\n  gst_headers += 'gstmacos.h'\n  gst_sources += 'gstmacos.m'",
    "if host_system == 'darwin'\n  gst_headers += 'gstmacos.h'\n  # EdenOS: omit gstmacos.m so libgstreamer stays pure POSIX/BSD",
    1,
)
s = s.replace(
    "if host_system == 'darwin'\n  extra_deps += dependency('appleframeworks', modules : ['Cocoa'])",
    "if false and host_system == 'darwin' # EdenOS: no Cocoa in libgstreamer\n  extra_deps += dependency('appleframeworks', modules : ['Cocoa'])",
    1,
)
open(p, "w", encoding="utf-8").write(s)
PYEOF

    # Idempotent patch on gst-libav: EdenOS P8-MEDIA-3 FFmpeg n7.1.2 is built
    # with --disable-avfilter; omit avdeinterlace so gst-libav links directly
    # against sysroot libavcodec/libavformat/libavutil with zero vendoring.
    /usr/bin/python3 - "$DEPS_ROOT/src/gst-libav-${GST_VER}" << 'PYEOF'
import os, sys

root = sys.argv[1]

p = os.path.join(root, "meson.build")
s = open(p, encoding="utf-8").read()
old1 = "libavfilter_dep = dependency('libavfilter', version: '>= 7.16.100',\n  fallback: ['FFmpeg', 'libavfilter_dep'])"
if old1 in s:
    s = s.replace(old1, "# EdenOS: libavfilter disabled in sysroot FFmpeg n7.1.2", 1)
s = s.replace(
    "libav_deps = [libavfilter_dep, libavformat_dep, libavcodec_dep, libavutil_dep]",
    "libav_deps = [libavformat_dep, libavcodec_dep, libavutil_dep]",
    1,
)
open(p, "w", encoding="utf-8").write(s)

p2 = os.path.join(root, "ext/libav/meson.build")
s2 = open(p2, encoding="utf-8").read()
s2 = s2.replace("    'gstavdeinterlace.c',\n", "", 1)
s2 = s2.replace("    'gstavvidcmp.c',\n", "", 1)
open(p2, "w", encoding="utf-8").write(s2)

p3 = os.path.join(root, "ext/libav/gstav.c")
s3 = open(p3, encoding="utf-8").read()
s3 = s3.replace(
    "  gst_ffmpegdeinterlace_register (plugin);\n",
    "  /* EdenOS: avdeinterlace omitted (no libavfilter in sysroot FFmpeg) */\n",
    1,
)
s3 = s3.replace(
    "  gst_ffmpegvidcmp_register (plugin);\n",
    "  /* EdenOS: avvidcmp omitted (no libavfilter in sysroot FFmpeg) */\n",
    1,
)
open(p3, "w", encoding="utf-8").write(s3)

p4 = os.path.join(root, "ext/libav/gstavviddec.c")
s4 = open(p4, encoding="utf-8").read()
s4 = s4.replace(
    'if (!strncmp (in_plugin->name, "lib", 3)) {',
    'if (!strncmp (in_plugin->name, "lib", 3) && strcmp (in_plugin->name, "libdav1d") != 0) {',
    1,
)
s4 = s4.replace(
    '    if (!strcmp (in_plugin->name, "hevc")) {\n      plugin_name = g_strdup ("h265");\n    } else {',
    '    if (!strcmp (in_plugin->name, "hevc")) {\n      plugin_name = g_strdup ("h265");\n    } else if (!strcmp (in_plugin->name, "libdav1d")) {\n      plugin_name = g_strdup ("av1");\n    } else {',
    1,
)
if "case AV_CODEC_ID_AV1:" not in s4:
    s4 = s4.replace(
        "      case AV_CODEC_ID_HEVC:\n",
        "      case AV_CODEC_ID_HEVC:\n      case AV_CODEC_ID_AV1:\n",
        1,
    )
while "      case AV_CODEC_ID_AV1:\n      case AV_CODEC_ID_AV1:\n" in s4:
    s4 = s4.replace(
        "      case AV_CODEC_ID_AV1:\n      case AV_CODEC_ID_AV1:\n",
        "      case AV_CODEC_ID_AV1:\n",
    )
open(p4, "w", encoding="utf-8").write(s4)
PYEOF
}
# wpe-media-recipe-end

ensure_sysroot_prereqs() {
    _arch="$1"
    _clang_arch="$2"
    _min_ver="$3"
    _extra_cflags="$4"
    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"
    _mm_prefix="$THIRD_PARTY/math-media-$_arch"

    mkdir -p "$_sysroot/usr/lib" "$_sysroot/usr/include"

    # 0. Ensure libz.1.dylib (required by both build-wpewebkit-deps.sh and GStreamer)
    if [ ! -f "$_sysroot/usr/lib/libz.1.dylib" ]; then
        _sdk_libz=""
        if [ "$_arch" = "arm64" ]; then
            _cand="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib/libz.1.dylib"
            [ -f "$_cand" ] && _sdk_libz="$_cand"
        else
            for _cand in \
                "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk/usr/lib/libz.1.dylib" \
                "$ROOT/out/amd64-sdk/usr/lib/libz.1.dylib"; do
                if [ -f "$_cand" ]; then
                    _sdk_libz="$_cand"
                    break
                fi
            done
        fi
        if [ -n "$_sdk_libz" ]; then
            echo "=== [$_arch] Auto-staging libz.1.dylib from $_sdk_libz -> $_sysroot/usr/lib ==="
            cp -f "$_sdk_libz" "$_sysroot/usr/lib/libz.1.dylib"
            chmod 755 "$_sysroot/usr/lib/libz.1.dylib"
        elif [ -d "$ROOT/Libraries/zlib" ]; then
            echo "=== [$_arch] Building libz.1.dylib from Libraries/zlib -> $_sysroot/usr/lib ==="
            _zsrc="$ROOT/Libraries/zlib"
            /usr/bin/clang -arch "$_clang_arch" $_extra_cflags -mmacosx-version-min="$_min_ver" \
                -isysroot "$HOST_SDK" -O2 -fPIC -DNO_FSEEKO -DNO_STRERROR \
                -DHAVE_vsnprintf -DHAVE_HIDDEN -I"$_zsrc" \
                -dynamiclib -install_name /usr/lib/libz.1.dylib \
                -current_version 1.2.12 -compatibility_version 1.0.0 \
                -o "$_sysroot/usr/lib/libz.1.dylib" \
                "$_zsrc/adler32.c" "$_zsrc/crc32.c" "$_zsrc/deflate.c" "$_zsrc/infback.c" \
                "$_zsrc/inffast.c" "$_zsrc/inflate.c" "$_zsrc/inftrees.c" "$_zsrc/trees.c" \
                "$_zsrc/zutil.c" "$_zsrc/compress.c" "$_zsrc/uncompr.c" "$_zsrc/gzclose.c" \
                "$_zsrc/gzlib.c" "$_zsrc/gzread.c" "$_zsrc/gzwrite.c"
            chmod 755 "$_sysroot/usr/lib/libz.1.dylib"
            codesign -s - -f "$_sysroot/usr/lib/libz.1.dylib" >/dev/null 2>&1 || true
        fi
    fi

    # 1. Fast-stage GLib family (+ pcre2 dep) from existing wpe-deps-<arch> stage before rebuilding
    _need_wpe_deps=0
    for _lib in libpcre2-8.0.dylib libglib-2.0.0.dylib libgobject-2.0.0.dylib libgmodule-2.0.0.dylib libgio-2.0.0.dylib; do
        if [ ! -f "$_sysroot/usr/lib/$_lib" ]; then
            if [ -f "$_stage/lib/$_lib" ]; then
                echo "=== [$_arch] Auto-staging $_lib from $_stage/lib -> $_sysroot/usr/lib ==="
                cp -a "$_stage/lib/${_lib%.0.dylib}"*.dylib "$_sysroot/usr/lib/" 2>/dev/null || \
                    cp -a "$_stage/lib/$_lib" "$_sysroot/usr/lib/$_lib"
            else
                _need_wpe_deps=1
            fi
        fi
    done
    if [ ! -f "$_stage/lib/pkgconfig/glib-2.0.pc" ]; then
        _need_wpe_deps=1
    fi
    if [ "$_need_wpe_deps" -eq 1 ]; then
        echo "=== [$_arch] Missing WPE GLib prerequisites; running build-wpewebkit-deps.sh --arch $_arch ==="
        bash "$ROOT/tools/build-wpewebkit-deps.sh" --arch "$_arch"
    fi

    # 2. Fast-stage FFmpeg/dav1d/opus from existing math-media-<arch> prefix before rebuilding
    _need_math_media=0
    for _lib in \
        libavcodec.61.dylib \
        libavformat.61.dylib \
        libavutil.59.dylib \
        libswresample.5.dylib \
        libswscale.8.dylib \
        libdav1d.7.dylib \
        libopus.0.dylib; do
        if [ ! -f "$_sysroot/usr/lib/$_lib" ]; then
            _stem="${_lib%%.*}"
            if [ -f "$_mm_prefix/lib/$_lib" ]; then
                echo "=== [$_arch] Auto-staging ${_stem} from $_mm_prefix/lib -> $_sysroot/usr/lib ==="
                cp -a "$_mm_prefix/lib/${_stem}"*.dylib "$_sysroot/usr/lib/"
            else
                _need_math_media=1
            fi
        fi
    done
    if [ "$_need_math_media" -eq 0 ] && [ -d "$_mm_prefix/include" ]; then
        for _inc in libavcodec libavformat libavutil libswresample libswscale dav1d opus; do
            if [ -d "$_mm_prefix/include/$_inc" ] && [ ! -d "$_sysroot/usr/include/$_inc" ]; then
                cp -R "$_mm_prefix/include/$_inc" "$_sysroot/usr/include/"
            fi
        done
    fi
    if [ "$_need_math_media" -eq 1 ]; then
        echo "=== [$_arch] Missing FFmpeg/dav1d/opus prerequisites; running build-math-media-upstream.sh --arch $_arch ==="
        bash "$ROOT/tools/build-math-media-upstream.sh" --arch "$_arch"
    fi
}

verify_sysroot_prereqs() {
    _arch="$1"
    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"
    _missing=0

    for _lib in \
        libglib-2.0.0.dylib \
        libgobject-2.0.0.dylib \
        libgmodule-2.0.0.dylib \
        libgio-2.0.0.dylib \
        libavcodec.61.dylib \
        libavformat.61.dylib \
        libavutil.59.dylib \
        libswresample.5.dylib \
        libswscale.8.dylib \
        libdav1d.7.dylib \
        libopus.0.dylib \
        libz.1.dylib; do
        if [ ! -f "$_sysroot/usr/lib/$_lib" ]; then
            echo "FAIL [$_arch]: missing required sysroot library $_sysroot/usr/lib/$_lib" >&2
            _missing=1
        fi
    done

    if [ ! -f "$_stage/lib/pkgconfig/glib-2.0.pc" ]; then
        echo "FAIL [$_arch]: missing $_stage/lib/pkgconfig/glib-2.0.pc (run build-wpewebkit-deps.sh first)" >&2
        _missing=1
    fi

    [ "$_missing" -eq 0 ] || exit 1
}

generate_media_sysroot_pc() {
    _arch="$1"
    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _pcdir="$DEPS_ROOT/sysroot-pc-$_arch"
    mkdir -p "$_pcdir"

    cat > "$_pcdir/libavutil.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libavutil
Description: EdenOS sysroot FFmpeg libavutil
Version: 59.39.100
Libs: \${libdir}/libavutil.59.dylib
Cflags: -I\${includedir}
EOF

    cat > "$_pcdir/libswresample.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libswresample
Description: EdenOS sysroot FFmpeg libswresample
Version: 5.3.100
Requires.private: libavutil
Libs: \${libdir}/libswresample.5.dylib
Cflags: -I\${includedir}
EOF

    cat > "$_pcdir/libswscale.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libswscale
Description: EdenOS sysroot FFmpeg libswscale
Version: 8.3.100
Requires.private: libavutil
Libs: \${libdir}/libswscale.8.dylib
Cflags: -I\${includedir}
EOF

    cat > "$_pcdir/libavcodec.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libavcodec
Description: EdenOS sysroot FFmpeg libavcodec
Version: 61.19.101
Requires.private: libswresample libavutil
Libs: \${libdir}/libavcodec.61.dylib
Cflags: -I\${includedir}
EOF

    cat > "$_pcdir/libavformat.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libavformat
Description: EdenOS sysroot FFmpeg libavformat
Version: 61.7.100
Requires.private: libavcodec libavutil
Libs: \${libdir}/libavformat.61.dylib
Cflags: -I\${includedir}
EOF

    cat > "$_pcdir/opus.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: Opus
Description: EdenOS sysroot libopus
Version: 1.5.2
Libs: \${libdir}/libopus.0.dylib
Cflags: -I\${includedir}/opus -I\${includedir}
EOF

    cat > "$_pcdir/dav1d.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: libdav1d
Description: EdenOS sysroot dav1d
Version: 1.5.0
Libs: \${libdir}/libdav1d.7.dylib
Cflags: -I\${includedir}
EOF

    if [ ! -f "$_pcdir/zlib.pc" ]; then
        cat > "$_pcdir/zlib.pc" <<EOF
prefix=$_sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$HOST_SDK/usr/include

Name: zlib
Description: EdenOS sysroot zlib
Version: 1.3.2
Libs: \${libdir}/libz.1.dylib
Cflags: -I\${includedir}
EOF
    fi
}

write_media_meson_cross_file() {
    _arch="$1"
    _clang_arch="$2"
    _cpu_family="$3"
    _min_ver="$4"
    _cross_file="$5"
    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"

    _c_extra=""
    if [ "$_arch" = "amd64" ]; then
        _c_extra="'-march=penryn', '-mno-avx', '-mno-avx2', '-mno-fma', "
    fi

    _c_cmd="'/usr/bin/clang'"
    _cpp_cmd="'/usr/bin/clang++'"
    if [ -n "$CCACHE" ]; then
        _c_cmd="'$CCACHE', '/usr/bin/clang'"
        _cpp_cmd="'$CCACHE', '/usr/bin/clang++'"
    fi

    cat > "$_cross_file" <<EOF
[binaries]
c = [$_c_cmd]
cpp = [$_cpp_cmd]
objc = [$_c_cmd]
ar = '/usr/bin/ar'
strip = '/usr/bin/strip'
pkg-config = '$PKG_CONFIG_BIN'

[built-in options]
c_args = ['-arch', '$_clang_arch', ${_c_extra}'-mmacosx-version-min=$_min_ver', '-isysroot', '$HOST_SDK', '-I$_stage/include', '-I$_sysroot/usr/include', '-O2']
cpp_args = ['-arch', '$_clang_arch', ${_c_extra}'-mmacosx-version-min=$_min_ver', '-isysroot', '$HOST_SDK', '-I$_stage/include', '-I$_sysroot/usr/include', '-O2']
c_link_args = ['-arch', '$_clang_arch', '-mmacosx-version-min=$_min_ver', '-isysroot', '$HOST_SDK', '-L$_stage/lib', '-L$_sysroot/usr/lib', '-Wl,-headerpad_max_install_names']
cpp_link_args = ['-arch', '$_clang_arch', '-mmacosx-version-min=$_min_ver', '-isysroot', '$HOST_SDK', '-L$_stage/lib', '-L$_sysroot/usr/lib', '-Wl,-headerpad_max_install_names']

[properties]
needs_exe_wrapper = true
have_c99_vsnprintf = true
have_c99_snprintf = true
have_unix98_printf = true
growing_stack = false

[host_machine]
system = 'darwin'
cpu_family = '$_cpu_family'
cpu = '$_clang_arch'
endian = 'little'
EOF
}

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
            *.dylib|*.so) ;;
            *) _soname="$_base_bin" ;;
        esac
        install_name_tool -id "${_want_dir}/${_soname}" "$_bin"
    fi

    for _dep in $(otool -L "$_bin" | tail -n +2 | awk '{print $1}'); do
        case "$_dep" in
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

make_relocatable_pcs() {
    _stage="$1"
    _pcdir="$_stage/lib/pkgconfig"
    [ -d "$_pcdir" ] || return 0
    /usr/bin/python3 - "$_pcdir" "$_stage" "${BREW_PREFIX:-}" << 'PYEOF'
import glob, os, sys
pcdir, stage, brew_prefix = sys.argv[1], sys.argv[2], sys.argv[3]
for path in glob.glob(os.path.join(pcdir, "gstreamer*.pc")):
    txt = open(path, encoding="utf-8").read()
    out_lines = []
    for line in txt.splitlines():
        if line.startswith("prefix="):
            out_lines.append("prefix=${pcfiledir}/../..")
        elif line.startswith("exec_prefix="):
            out_lines.append("exec_prefix=${prefix}")
        elif line.startswith("libdir="):
            out_lines.append("libdir=${prefix}/lib")
        elif line.startswith("includedir="):
            out_lines.append("includedir=${prefix}/include")
        elif line.startswith("pluginsdir="):
            out_lines.append("pluginsdir=/usr/lib/gstreamer-1.0")
        else:
            line = line.replace(stage, "${prefix}")
            for pfx in filter(None, {brew_prefix, "/opt/homebrew", "/usr/local"}):  # probe: strip host prefix
                line = line.replace(f"-L{pfx}/lib", "").replace(f"-I{pfx}/include", "")
            out_lines.append(line)
    open(path, "w", encoding="utf-8").write("\n".join(out_lines) + "\n")
PYEOF
}

prebuilt_name() {
    _key=$({
        sed -n '/^# wpe-media-recipe-begin/,/^# wpe-media-recipe-end/p' "$ROOT/tools/build-wpewebkit-media.sh"
        cat "$PLUGINS_SRC/gst_edenaudio.c" "$PLUGINS_SRC/gst_edenvideo.c"
        echo "$GST_VER|$_clang_arch|$_min_ver|$_extra_cflags"
    } | shasum -a 256 | cut -c1-12)
    prebuilt_pkg_name wpe-media "$GST_VER" "$1" "$_key"
}

restore_prebuilt() {
    _tmp="$BUILD_ROOT/.wpe-restore-media-$_arch.$$"
    rm -rf "$_tmp"
    mkdir -p "$_tmp" "$_stage/lib/pkgconfig" "$_stage/lib/gstreamer-1.0" "$_stage/include" \
             "$_sysroot/usr/lib/gstreamer-1.0" "$_sysroot/usr/libexec/gstreamer-1.0" || return 1
    if prebuilt_try_restore "$_pkg" "$_tmp" &&
        cp -R "$_tmp/stage/." "$_stage/" &&
        cp -R "$_tmp/sysroot-lib/." "$_sysroot/usr/lib/" &&
        if [ -d "$_tmp/sysroot-libexec" ]; then cp -R "$_tmp/sysroot-libexec/." "$_sysroot/usr/libexec/"; fi; then
        rm -rf "$_tmp"
        return 0
    fi
    rm -rf "$_tmp"
    return 1
}

pack_prebuilt() {
    _tmp="$BUILD_ROOT/.wpe-pack-media-$_arch.$$"
    rm -rf "$_tmp"
    mkdir -p "$_tmp/stage/lib/pkgconfig" "$_tmp/stage/lib/gstreamer-1.0" "$_tmp/stage/include" \
             "$_tmp/sysroot-lib/gstreamer-1.0" "$_tmp/sysroot-libexec"

    cp -a "$_stage"/lib/libgst*.dylib "$_tmp/stage/lib/"
    cp -a "$_stage"/lib/gstreamer-1.0/*.dylib "$_tmp/stage/lib/gstreamer-1.0/"
    cp -f "$_stage"/lib/pkgconfig/gstreamer*.pc "$_tmp/stage/lib/pkgconfig/"
    cp -R "$_stage/include/gstreamer-1.0" "$_tmp/stage/include/"
    if [ -d "$_stage/lib/gstreamer-1.0/include" ]; then
        cp -R "$_stage/lib/gstreamer-1.0/include" "$_tmp/stage/lib/gstreamer-1.0/"
    fi

    cp -a "$_sysroot"/usr/lib/libgst*.dylib "$_tmp/sysroot-lib/"
    cp -a "$_sysroot"/usr/lib/gstreamer-1.0/*.dylib "$_tmp/sysroot-lib/gstreamer-1.0/"
    if [ -d "$_sysroot/usr/libexec/gstreamer-1.0" ]; then
        cp -R "$_sysroot/usr/libexec/gstreamer-1.0" "$_tmp/sysroot-libexec/"
    fi

    prebuilt_pack "$_pkg" "$_tmp"
    rm -rf "$_tmp"
}

build_eden_plugins() {
    _arch="$1"
    _clang_arch="$2"
    _min_ver="$3"
    _extra_cflags="$4"
    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"

    mkdir -p "$_stage/lib/gstreamer-1.0" "$_sysroot/usr/lib/gstreamer-1.0"

    echo "--- [$_arch] 5/6: gst-edenaudio (MPL-2.0 -> libgstedenaudio.dylib) ---"
    /usr/bin/clang -arch "$_clang_arch" $_extra_cflags -mmacosx-version-min="$_min_ver" \
        -isysroot "$HOST_SDK" -O2 -Wall -Wextra -fPIC -dynamiclib \
        -install_name "/usr/lib/gstreamer-1.0/libgstedenaudio.dylib" \
        -Wl,-headerpad_max_install_names \
        -I"$_stage/include/gstreamer-1.0" \
        -I"$_stage/lib/gstreamer-1.0/include" \
        -I"$_stage/include/glib-2.0" \
        -I"$_stage/lib/glib-2.0/include" \
        -I"$_stage/include" \
        -o "$_stage/lib/gstreamer-1.0/libgstedenaudio.dylib" \
        "$PLUGINS_SRC/gst_edenaudio.c" \
        "$_sysroot/usr/lib/libgstaudio-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgstbase-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgstreamer-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgobject-2.0.0.dylib" \
        "$_sysroot/usr/lib/libglib-2.0.0.dylib" \
        -framework AudioToolbox -framework CoreFoundation
    fixup_macho "$_stage/lib/gstreamer-1.0/libgstedenaudio.dylib" "/usr/lib/gstreamer-1.0" "$_stage" 0
    cp -f "$_stage/lib/gstreamer-1.0/libgstedenaudio.dylib" "$_sysroot/usr/lib/gstreamer-1.0/libgstedenaudio.dylib"

    echo "--- [$_arch] 6/6: gst-edenvideo (MPL-2.0 -> libgstedenvideo.dylib) ---"
    /usr/bin/clang -arch "$_clang_arch" $_extra_cflags -mmacosx-version-min="$_min_ver" \
        -isysroot "$HOST_SDK" -O2 -Wall -Wextra -fPIC -dynamiclib \
        -install_name "/usr/lib/gstreamer-1.0/libgstedenvideo.dylib" \
        -Wl,-headerpad_max_install_names \
        -I"$_stage/include/gstreamer-1.0" \
        -I"$_stage/lib/gstreamer-1.0/include" \
        -I"$_stage/include/glib-2.0" \
        -I"$_stage/lib/glib-2.0/include" \
        -I"$_stage/include" \
        -o "$_stage/lib/gstreamer-1.0/libgstedenvideo.dylib" \
        "$PLUGINS_SRC/gst_edenvideo.c" \
        "$_sysroot/usr/lib/libgstvideo-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgstbase-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgstreamer-1.0.0.dylib" \
        "$_sysroot/usr/lib/libgobject-2.0.0.dylib" \
        "$_sysroot/usr/lib/libglib-2.0.0.dylib" \
        -framework IOSurface -framework CoreFoundation
    fixup_macho "$_stage/lib/gstreamer-1.0/libgstedenvideo.dylib" "/usr/lib/gstreamer-1.0" "$_stage" 0
    cp -f "$_stage/lib/gstreamer-1.0/libgstedenvideo.dylib" "$_sysroot/usr/lib/gstreamer-1.0/libgstedenvideo.dylib"
}

stage_meson_dest() {
    _dest="$1"
    _stage="$2"
    _sysroot="$3"

    if [ -d "$_dest/usr/include" ]; then
        mkdir -p "$_stage/include"
        cp -R "$_dest/usr/include/." "$_stage/include/"
    fi
    if [ -d "$_dest/usr/lib/pkgconfig" ]; then
        mkdir -p "$_stage/lib/pkgconfig"
        cp -f "$_dest/usr/lib/pkgconfig/"*.pc "$_stage/lib/pkgconfig/" 2>/dev/null || true
    fi
    if [ -d "$_dest/usr/lib/gstreamer-1.0/include" ]; then
        mkdir -p "$_stage/lib/gstreamer-1.0/include"
        cp -R "$_dest/usr/lib/gstreamer-1.0/include/." "$_stage/lib/gstreamer-1.0/include/"
    fi

    mkdir -p "$_stage/lib/gstreamer-1.0" "$_sysroot/usr/lib/gstreamer-1.0"

    for _d in "$_dest"/usr/lib/lib*.dylib; do
        [ -e "$_d" ] || continue
        _base=$(basename "$_d")
        case "$_base" in
            libglib*|libgobject*|libgmodule*|libgio*|libav*|libsw*|libdav1d*|libopus*|libz.*|libffi*|libiconv*)
                echo "FAIL: duplicate vendored sysroot library detected: $_base" >&2
                exit 1
                ;;
        esac
        if [ -L "$_d" ]; then
            cp -a "$_d" "$_stage/lib/$_base"
            cp -a "$_d" "$_sysroot/usr/lib/$_base"
        else
            fixup_macho "$_d" "/usr/lib" "$_stage" 0
            cp -f "$_d" "$_stage/lib/$_base"
            cp -f "$_d" "$_sysroot/usr/lib/$_base"
        fi
    done

    for _p in "$_dest"/usr/lib/gstreamer-1.0/*.dylib; do
        [ -f "$_p" ] || continue
        _pbase=$(basename "$_p")
        fixup_macho "$_p" "/usr/lib/gstreamer-1.0" "$_stage" 0
        cp -f "$_p" "$_stage/lib/gstreamer-1.0/$_pbase"
        cp -f "$_p" "$_sysroot/usr/lib/gstreamer-1.0/$_pbase"
    done

    if [ -d "$_dest/usr/libexec/gstreamer-1.0" ]; then
        mkdir -p "$_sysroot/usr/libexec/gstreamer-1.0"
        for _exe in "$_dest"/usr/libexec/gstreamer-1.0/*; do
            [ -f "$_exe" ] || continue
            _ebase=$(basename "$_exe")
            fixup_macho "$_exe" "/usr/libexec/gstreamer-1.0" "$_stage" 1
            cp -f "$_exe" "$_sysroot/usr/libexec/gstreamer-1.0/$_ebase"
        done
    fi

    make_relocatable_pcs "$_stage"
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _clang_arch="arm64"
        _cpu_family="aarch64"
        _min_ver="11.0"
        _extra_cflags=""
    else
        _clang_arch="x86_64"
        _cpu_family="x86_64"
        _min_ver="10.15"
        _extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    ensure_sysroot_prereqs "$_arch" "$_clang_arch" "$_min_ver" "$_extra_cflags"
    verify_sysroot_prereqs "$_arch"

    _sysroot="$BUILD_ROOT/sysroot-$_arch"
    _stage="$BUILD_ROOT/wpe-deps-$_arch"
    _work="$DEPS_ROOT/build-media-$_arch"
    _sysroot_pc="$DEPS_ROOT/sysroot-pc-$_arch"
    _cross_file="$_work/meson-cross.ini"

    generate_media_sysroot_pc "$_arch"

    _pkg=$(prebuilt_name "$_arch")
    _built=0
    if ! restore_prebuilt; then
        _built=1
        DO_CLEAN=1 # never cache leftovers of an older recipe under this one's hash
        fetch_and_patch_sources

        if [ "$DO_CLEAN" -eq 1 ]; then
            rm -rf "$_work"
        fi
        mkdir -p "$_work" "$_stage/lib/pkgconfig" "$_stage/lib/gstreamer-1.0" "$_stage/include"
        write_media_meson_cross_file "$_arch" "$_clang_arch" "$_cpu_family" "$_min_ver" "$_cross_file"

        export PKG_CONFIG_LIBDIR="$_stage/lib/pkgconfig:$_sysroot_pc"
        unset PKG_CONFIG_PATH || true

        echo "================================================================"
        echo "=== Building LGPL-2.1 GStreamer ${GST_VER} + Eden plugins [$_arch] ==="
        echo "================================================================"

# wpe-media-recipe-begin
        # 1. gstreamer core (LGPL-2.1)
        echo "--- [$_arch] 1/6: gstreamer ${GST_VER} (LGPL-2.1) ---"
        _gst_build="$_work/gstreamer"
        if [ ! -f "$_gst_build/build.ninja" ] || [ "$DO_CLEAN" -eq 1 ]; then
            rm -rf "$_gst_build"
            run_meson setup "$_gst_build" "$DEPS_ROOT/src/gstreamer-${GST_VER}" \
                --cross-file "$_cross_file" \
                --prefix=/usr \
                --libdir=lib \
                --libexecdir=libexec \
                --buildtype=release \
                --default-library=shared \
                -Dintrospection=disabled \
                -Dnls=disabled \
                -Dtests=disabled \
                -Dexamples=disabled \
                -Dbenchmarks=disabled \
                -Ddoc=disabled \
                -Dtools=disabled \
                -Dcheck=disabled \
                -Dptp-helper=disabled \
                -Dtracer_hooks=false \
                -Dcoretracers=disabled \
                -Dbash-completion=disabled \
                -Dlibunwind=disabled \
                -Dlibdw=disabled \
                -Ddbghelp=disabled \
                -Dgst_debug=true \
                -Dregistry=true
        fi
        ninja -C "$_gst_build" -j"$JOBS"
        rm -rf "$_work/dest-gstreamer"
        DESTDIR="$_work/dest-gstreamer" ninja -C "$_gst_build" install
        stage_meson_dest "$_work/dest-gstreamer" "$_stage" "$_sysroot"

        # 2. gst-plugins-base (LGPL-2.1, links sysroot libopus + zlib)
        echo "--- [$_arch] 2/6: gst-plugins-base ${GST_VER} (LGPL-2.1) ---"
        _base_build="$_work/gst-plugins-base"
        if [ ! -f "$_base_build/build.ninja" ] || [ "$DO_CLEAN" -eq 1 ]; then
            rm -rf "$_base_build"
            run_meson setup "$_base_build" "$DEPS_ROOT/src/gst-plugins-base-${GST_VER}" \
                --cross-file "$_cross_file" \
                --prefix=/usr \
                --libdir=lib \
                --buildtype=release \
                --default-library=shared \
                -Dauto_features=disabled \
                -Dapp=enabled \
                -Daudioconvert=enabled \
                -Daudioresample=enabled \
                -Daudiotestsrc=enabled \
                -Dgio=enabled \
                -Dopus=enabled \
                -Dplayback=enabled \
                -Drawparse=enabled \
                -Dtypefind=enabled \
                -Dvideoconvertscale=enabled \
                -Dvideotestsrc=enabled \
                -Dvolume=enabled \
                -Dgl=disabled \
                -Dorc=disabled \
                -Dintrospection=disabled \
                -Dnls=disabled \
                -Dtests=disabled \
                -Dexamples=disabled \
                -Ddoc=disabled \
                -Dtools=disabled
        fi
        ninja -C "$_base_build" -j"$JOBS"
        rm -rf "$_work/dest-base"
        DESTDIR="$_work/dest-base" ninja -C "$_base_build" install
        stage_meson_dest "$_work/dest-base" "$_stage" "$_sysroot"

        # 3. gst-plugins-good (LGPL-2.1, minimal web media demuxers/parsers)
        echo "--- [$_arch] 3/6: gst-plugins-good ${GST_VER} (LGPL-2.1) ---"
        _good_build="$_work/gst-plugins-good"
        if [ ! -f "$_good_build/build.ninja" ] || [ "$DO_CLEAN" -eq 1 ]; then
            rm -rf "$_good_build"
            run_meson setup "$_good_build" "$DEPS_ROOT/src/gst-plugins-good-${GST_VER}" \
                --cross-file "$_cross_file" \
                --prefix=/usr \
                --libdir=lib \
                --buildtype=release \
                --default-library=shared \
                -Dauto_features=disabled \
                -Daudioparsers=enabled \
                -Dautodetect=enabled \
                -Did3demux=enabled \
                -Disomp4=enabled \
                -Dmatroska=enabled \
                -Dvideofilter=enabled \
                -Dwavparse=enabled \
                -Dorc=disabled \
                -Dnls=disabled \
                -Dtests=disabled \
                -Dexamples=disabled \
                -Ddoc=disabled \
                -Dasm=disabled
        fi
        ninja -C "$_good_build" -j"$JOBS"
        rm -rf "$_work/dest-good"
        DESTDIR="$_work/dest-good" ninja -C "$_good_build" install
        stage_meson_dest "$_work/dest-good" "$_stage" "$_sysroot"

        # 4. gst-libav (LGPL-2.1, links sysroot P8-MEDIA-3 FFmpeg n7.1.2)
        echo "--- [$_arch] 4/6: gst-libav ${GST_VER} (LGPL-2.1 -> sysroot FFmpeg n7.1.2) ---"
        _libav_build="$_work/gst-libav"
        if [ ! -f "$_libav_build/build.ninja" ] || [ "$DO_CLEAN" -eq 1 ]; then
            rm -rf "$_libav_build"
            run_meson setup "$_libav_build" "$DEPS_ROOT/src/gst-libav-${GST_VER}" \
                --cross-file "$_cross_file" \
                --prefix=/usr \
                --libdir=lib \
                --buildtype=release \
                --default-library=shared \
                -Dtests=disabled \
                -Ddoc=disabled
        fi
        ninja -C "$_libav_build" -j"$JOBS"
        rm -rf "$_work/dest-libav"
        DESTDIR="$_work/dest-libav" ninja -C "$_libav_build" install
        stage_meson_dest "$_work/dest-libav" "$_stage" "$_sysroot"
# wpe-media-recipe-end

        # 5-6. EdenOS MPL-2.0 GStreamer plugins (edenaudio + edenvideo)
        build_eden_plugins "$_arch" "$_clang_arch" "$_min_ver" "$_extra_cflags"
    fi

    # Verify zero host/Homebrew/@rpath leaks and zero AVX on amd64
    echo "--- [$_arch] Verifying all staged GStreamer libraries & plugins via verify-bin.sh ---"
    _count=0
    for _bin in "$_sysroot"/usr/lib/libgst*.dylib "$_sysroot"/usr/lib/gstreamer-1.0/*.dylib; do
        [ -f "$_bin" ] && [ ! -L "$_bin" ] || continue
        sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_bin"
        _count=$((_count + 1))
    done

    # Verify gst-libav links directly to /usr/lib/libavcodec.61.dylib
    if ! otool -L "$_sysroot/usr/lib/gstreamer-1.0/libgstlibav.dylib" | grep -q "/usr/lib/libavcodec.61.dylib"; then
        echo "FAIL [$_arch]: libgstlibav.dylib does not link /usr/lib/libavcodec.61.dylib" >&2
        exit 1
    fi

    # Verify zero host/Homebrew leaks in gstreamer .pc files
    if grep -rn "/opt/homebrew" "$_stage/lib/pkgconfig"/gstreamer*.pc >/dev/null 2>&1; then # probe: leak check
        echo "FAIL [$_arch]: host homebrew prefix leak in $_stage/lib/pkgconfig/gstreamer*.pc" >&2
        exit 1
    fi

    if [ "$_built" -eq 1 ]; then
        pack_prebuilt
    fi

    echo "=== [$_arch] GStreamer ${GST_VER} + gst-edenaudio + gst-edenvideo PASS ($_count binaries verified) ==="
}

for _a in $ARCHES; do
    build_arch "$_a"
done

echo "=== build-wpewebkit-media.sh DONE (arch=$ARCH_MODE) ==="
