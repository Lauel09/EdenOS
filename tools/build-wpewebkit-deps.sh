#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-wpewebkit-deps.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for the minimal WPE WebKit 2.54.5 dynamic (.dylib) runtime stack:
#   - pcre2 10.45            (BSD-3-Clause)
#   - libpsl 0.21.5          (MIT, required by libsoup 3.6)
#   - GLib / GIO 2.82.5      (LGPL-2.1, internal static proxy-libintl 0.4)
#   - glib-networking 2.80.1 (LGPL-2.1, OpenSSL backend ONLY -> /etc/ssl/cert.pem, 0 GnuTLS)
#   - libsoup 3.6.5          (LGPL-2.1, HTTP/1.1 + HTTP/2 via sysroot libnghttp2)
#
# Reuses existing sysroot libraries with ZERO duplicate vendoring:
#   libffi, libnghttp2, libssl/libcrypto (OpenSSL 3), libsqlite3, libxml2,
#   libz, libiconv, libicu*
#
# Output layout (out-of-tree, never inside EdenOS git):
#   ../build/third_party/wpe-deps/{tarballs,src,build-<arch>,sysroot-pc-<arch>}
#   ../build/wpe-deps-{arm64,amd64}/{lib,include,lib/pkgconfig,lib/gio/modules}
#   ../build/sysroot-{arm64,amd64}/usr/lib/{*.dylib,gio/modules/*.so}
#
# Usage: tools/build-wpewebkit-deps.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail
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
_extra_path=""
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _extra_path="${_extra_path:+$_extra_path:}$BREW_PREFIX/bin"
[ -d /usr/local/bin ] && _extra_path="${_extra_path:+$_extra_path:}/usr/local/bin"
export PATH="${_extra_path:+$_extra_path:}${PATH:-/usr/bin:/bin:/usr/sbin:/sbin}:/usr/bin:/bin:/usr/sbin:/sbin"

CCACHE=$(command -v ccache 2>/dev/null || true)
PKG_CONFIG_BIN=$(command -v pkg-config 2>/dev/null || true)

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
DEPS_ROOT="$THIRD_PARTY/wpe-deps"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
export CCACHE_DIR="${CCACHE_DIR:-$BUILD_ROOT/ccache}"

# Pinned upstream versions (all permissive or LGPL-2.1 dynamic; zero GPL/GnuTLS)
PCRE2_VER="10.45"
PCRE2_URL="https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.45/pcre2-10.45.tar.bz2"

LIBPSL_VER="0.21.5"
LIBPSL_URL="https://github.com/rockdaboot/libpsl/releases/download/0.21.5/libpsl-0.21.5.tar.gz"

GLIB_VER="2.82.5"
GLIB_URL="https://download.gnome.org/sources/glib/2.82/glib-2.82.5.tar.xz"

PROXY_LIBINTL_REV="0.4"
PROXY_LIBINTL_REPO="https://github.com/frida/proxy-libintl.git"

GLIB_NET_VER="2.80.1"
GLIB_NET_URL="https://download.gnome.org/sources/glib-networking/2.80/glib-networking-2.80.1.tar.xz"

LIBSOUP_VER="3.6.5"
LIBSOUP_URL="https://download.gnome.org/sources/libsoup/3.6/libsoup-3.6.5.tar.xz"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--clean]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            ;;
        -h|--help)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean]"
            exit 0
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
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
    local name="$1" url="$2" file="$3"
    local dst="$DEPS_ROOT/tarballs/$file"
    if [ ! -f "$dst" ]; then
        echo "[fetch] $name from $url"
        curl -fL --retry 3 -o "$dst.tmp" "$url"
        mv "$dst.tmp" "$dst"
    else
        echo "[fetch] Using cached $file"
    fi
}

fetch_and_patch_sources() {
    mkdir -p "$DEPS_ROOT/tarballs" "$DEPS_ROOT/src"

    fetch_tar "pcre2-${PCRE2_VER}" "$PCRE2_URL" "pcre2-${PCRE2_VER}.tar.bz2"
    fetch_tar "libpsl-${LIBPSL_VER}" "$LIBPSL_URL" "libpsl-${LIBPSL_VER}.tar.gz"
    fetch_tar "glib-${GLIB_VER}" "$GLIB_URL" "glib-${GLIB_VER}.tar.xz"
    fetch_tar "glib-networking-${GLIB_NET_VER}" "$GLIB_NET_URL" "glib-networking-${GLIB_NET_VER}.tar.xz"
    fetch_tar "libsoup-${LIBSOUP_VER}" "$LIBSOUP_URL" "libsoup-${LIBSOUP_VER}.tar.xz"

    [ -d "$DEPS_ROOT/src/pcre2-${PCRE2_VER}" ] || \
        tar -xjf "$DEPS_ROOT/tarballs/pcre2-${PCRE2_VER}.tar.bz2" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libpsl-${LIBPSL_VER}" ] || \
        tar -xzf "$DEPS_ROOT/tarballs/libpsl-${LIBPSL_VER}.tar.gz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/glib-${GLIB_VER}" ] || \
        tar -xJf "$DEPS_ROOT/tarballs/glib-${GLIB_VER}.tar.xz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/glib-networking-${GLIB_NET_VER}" ] || \
        tar -xJf "$DEPS_ROOT/tarballs/glib-networking-${GLIB_NET_VER}.tar.xz" -C "$DEPS_ROOT/src"
    [ -d "$DEPS_ROOT/src/libsoup-${LIBSOUP_VER}" ] || \
        tar -xJf "$DEPS_ROOT/tarballs/libsoup-${LIBSOUP_VER}.tar.xz" -C "$DEPS_ROOT/src"

    if [ ! -f "$DEPS_ROOT/src/glib-${GLIB_VER}/subprojects/proxy-libintl/meson.build" ]; then
        echo "[fetch] Cloning proxy-libintl ${PROXY_LIBINTL_REV} (LGPL-2.1)..."
        rm -rf "$DEPS_ROOT/src/glib-${GLIB_VER}/subprojects/proxy-libintl"
        git clone --depth 1 --branch "$PROXY_LIBINTL_REV" \
            "$PROXY_LIBINTL_REPO" "$DEPS_ROOT/src/glib-${GLIB_VER}/subprojects/proxy-libintl"
    fi

    # Patch 1: GLib on EdenOS uses the pure POSIX/BSD backend (no Carbon/AppKit/LaunchServices),
    # keeping libglib/libgio lightweight and usable in headless WPENetworkProcess & CLI tools.
    python3 - "$DEPS_ROOT/src/glib-${GLIB_VER}/meson.build" \
               "$DEPS_ROOT/src/glib-${GLIB_VER}/gio/giomodule.c" <<'PY'
import sys
p, g = sys.argv[1], sys.argv[2]
s = open(p, encoding="utf-8").read()
old = "if host_system == 'darwin'\n  add_languages('objc', native: false, required: true)"
new = "if false and host_system == 'darwin' # EdenOS: pure POSIX/BSD GLib without Carbon/AppKit\n  add_languages('objc', native: false, required: true)"
if old in s:
    s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)
    print("[patch] Disabled Carbon/Cocoa in GLib meson.build (pure POSIX/BSD backend)")

gs = open(g, encoding="utf-8").read()
old_g = "#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1090"
new_g = "#if defined(HAVE_COCOA) && MAC_OS_X_VERSION_MIN_REQUIRED >= 1090"
if old_g in gs:
    gs = gs.replace(old_g, new_g)
    open(g, "w", encoding="utf-8").write(gs)
    print("[patch] Guarded g_cocoa_notification_backend_get_type with HAVE_COCOA in giomodule.c")
PY

    # Patch 2: glib-networking OpenSSL backend uses EdenOS CA bundle /etc/ssl/cert.pem
    # instead of macOS Security.framework SecTrustSettingsCopyCertificates.
    python3 - "$DEPS_ROOT/src/glib-networking-${GLIB_NET_VER}/tls/openssl/gtlsdatabase-openssl.c" \
               "$DEPS_ROOT/src/glib-networking-${GLIB_NET_VER}/tls/openssl/meson.build" <<'PY'
import sys

c_path, m_path = sys.argv[1], sys.argv[2]
cs = open(c_path, encoding="utf-8").read()
old_inc = "#ifdef __APPLE__\n#include <Security/Security.h>"
new_inc = "#if 0 && defined(__APPLE__) /* EdenOS uses /etc/ssl/cert.pem */\n#include <Security/Security.h>"
if old_inc in cs:
    cs = cs.replace(old_inc, new_inc, 1)

old_pop = """static gboolean
populate_store (X509_STORE  *store,
                GError     **error)
{
  if (!X509_STORE_set_default_paths (store))"""
new_pop = """static gboolean
populate_store (X509_STORE  *store,
                GError     **error)
{
  if (g_file_test ("/etc/ssl/cert.pem", G_FILE_TEST_EXISTS))
    {
      if (X509_STORE_load_locations (store, "/etc/ssl/cert.pem", NULL))
        return TRUE;
    }
  if (!X509_STORE_set_default_paths (store))"""
if old_pop in cs:
    cs = cs.replace(old_pop, new_pop, 1)
open(c_path, "w", encoding="utf-8").write(cs)

ms = open(m_path, encoding="utf-8").read()
old_m = "if ['darwin', 'ios'].contains(host_system)\n  deps += [\n    security_dep,\n  ]"
new_m = "if false and ['darwin', 'ios'].contains(host_system) # EdenOS uses /etc/ssl/cert.pem\n  deps += [\n    security_dep,\n  ]"
if old_m in ms:
    ms = ms.replace(old_m, new_m, 1)
    open(m_path, "w", encoding="utf-8").write(ms)
    print("[patch] Configured glib-networking OpenSSL to use /etc/ssl/cert.pem (no Security.framework)")
PY
}

verify_sysroot_prereqs() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local missing=0
    for lib in \
        libffi.dylib \
        libnghttp2.14.dylib \
        libssl.3.dylib \
        libcrypto.3.dylib \
        libsqlite3.dylib \
        libxml2.2.dylib \
        libz.1.dylib \
        libiconv.2.dylib; do
        if [ ! -f "$sysroot/usr/lib/$lib" ]; then
            echo "FAIL [$arch]: missing required sysroot library $sysroot/usr/lib/$lib" >&2
            missing=1
        fi
    done
    [ "$missing" -eq 0 ] || exit 1
}

# Create isolated pkg-config files pointing strictly at existing sysroot libs
# (and HOST_SDK headers where sysroot headers aren't duplicated) so Meson NEVER
# leaks /opt/homebrew or duplicates sysroot libraries.
generate_sysroot_pc() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local pcdir="$DEPS_ROOT/sysroot-pc-$arch"
    mkdir -p "$pcdir"

    cat > "$pcdir/libffi.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$HOST_SDK/usr/include/ffi

Name: libffi
Description: EdenOS sysroot libffi
Version: 3.4.6
Libs: \${libdir}/libffi.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/zlib.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$HOST_SDK/usr/include

Name: zlib
Description: EdenOS sysroot zlib
Version: 1.3.2
Libs: \${libdir}/libz.1.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/sqlite3.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$sysroot/usr/include

Name: SQLite
Description: EdenOS sysroot SQLite
Version: 3.46.0
Libs: \${libdir}/libsqlite3.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/libxml-2.0.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$HOST_SDK/usr/include/libxml2

Name: libXML
Description: EdenOS sysroot libxml2
Version: 2.9.13
Libs: \${libdir}/libxml2.2.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/libnghttp2.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$sysroot/usr/include

Name: libnghttp2
Description: EdenOS sysroot nghttp2
Version: 1.71.0
Libs: \${libdir}/libnghttp2.14.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/libcrypto.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$sysroot/usr/include

Name: OpenSSL-libcrypto
Description: EdenOS sysroot OpenSSL libcrypto
Version: 3.5.10
Libs: \${libdir}/libcrypto.3.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/libssl.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$sysroot/usr/include

Name: OpenSSL-libssl
Description: EdenOS sysroot OpenSSL libssl
Version: 3.5.10
Requires.private: libcrypto
Libs: \${libdir}/libssl.3.dylib
Cflags: -I\${includedir}
EOF

    cat > "$pcdir/openssl.pc" <<EOF
prefix=$sysroot/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=$sysroot/usr/include

Name: OpenSSL
Description: EdenOS sysroot OpenSSL
Version: 3.5.10
Requires: libssl libcrypto
EOF
}

write_meson_cross_file() {
    local arch="$1"
    local clang_arch="$2"
    local cpu_family="$3"
    local min_ver="$4"
    local cross_file="$5"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local stage="$BUILD_ROOT/wpe-deps-$arch"

    local c_extra=""
    if [ "$arch" = "amd64" ]; then
        c_extra="'-march=penryn', '-mno-avx', '-mno-avx2', '-mno-fma', "
    fi

    local c_cmd="'/usr/bin/clang'"
    local cpp_cmd="'/usr/bin/clang++'"
    if [ -n "$CCACHE" ]; then
        c_cmd="'$CCACHE', '/usr/bin/clang'"
        cpp_cmd="'$CCACHE', '/usr/bin/clang++'"
    fi

    [ -n "$PKG_CONFIG_BIN" ] || { echo "FAIL: pkg-config not found in PATH" >&2; exit 1; }

    cat > "$cross_file" <<EOF
[binaries]
c = [$c_cmd]
cpp = [$cpp_cmd]
objc = [$c_cmd]
ar = '/usr/bin/ar'
strip = '/usr/bin/strip'
pkg-config = '$PKG_CONFIG_BIN'

[built-in options]
c_args = ['-arch', '$clang_arch', $c_extra'-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-I$stage/include', '-I$sysroot/usr/include', '-O2']
cpp_args = ['-arch', '$clang_arch', $c_extra'-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-I$stage/include', '-I$sysroot/usr/include', '-O2']
c_link_args = ['-arch', '$clang_arch', '-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-L$stage/lib', '-L$sysroot/usr/lib', '-Wl,-headerpad_max_install_names']
cpp_link_args = ['-arch', '$clang_arch', '-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-L$stage/lib', '-L$sysroot/usr/lib', '-Wl,-headerpad_max_install_names']

[properties]
needs_exe_wrapper = true
have_c99_vsnprintf = true
have_c99_snprintf = true
have_unix98_printf = true
growing_stack = false

[host_machine]
system = 'darwin'
cpu_family = '$cpu_family'
cpu = '$clang_arch'
endian = 'little'
EOF
}

# Normalize a Mach-O dylib or GIO module's install_name and linked dependencies
# so every reference to staged libs uses /usr/lib/<soname> with 0 @rpath or host leaks.
fixup_macho() {
    local bin="$1"
    local want_dir="$2"
    local stage="$3"

    chmod 755 "$bin"
    local cur_id soname
    cur_id=$(otool -D "$bin" | tail -n 1)
    soname=$(basename "$cur_id")
    [ -n "$soname" ] || soname=$(basename "$bin")
    install_name_tool -id "${want_dir}/${soname}" "$bin"

    local deps
    deps=$(otool -L "$bin" | tail -n +2 | awk '{print $1}')
    for dep in $deps; do
        case "$dep" in
            @rpath/*|"$stage"/lib/*|"$BUILD_ROOT"/*)
                local base
                base=$(basename "$dep")
                install_name_tool -change "$dep" "/usr/lib/$base" "$bin"
                ;;
        esac
    done

    # Strip any LC_RPATH entries so verify-bin.sh sees zero @rpath references
    local rpaths
    rpaths=$(otool -l "$bin" | awk '/cmd LC_RPATH/{f=1;next} f&&/path /{print $2;f=0}' || true)
    for rp in $rpaths; do
        install_name_tool -delete_rpath "$rp" "$bin" 2>/dev/null || true
    done

    codesign -s - -f "$bin" >/dev/null 2>&1 || true
}

make_relocatable_pcs() {
    local stage="$1"
    local pcdir="$stage/lib/pkgconfig"
    [ -d "$pcdir" ] || return 0
    python3 - "$pcdir" "$stage" "${BREW_PREFIX:-}" <<'PY'
import glob, os, sys
pcdir, stage, brew_prefix = sys.argv[1], sys.argv[2], sys.argv[3]
for path in glob.glob(os.path.join(pcdir, "*.pc")):
    txt = open(path, encoding="utf-8").read()
    # Make prefix relocatable via ${pcfiledir}/../..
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
        else:
            line = line.replace(stage, "${prefix}")
            # Never leak host Homebrew or /usr/local flags into .pc files
            for pfx in filter(None, {brew_prefix, "/opt/homebrew", "/usr/local"}):  # probe: strip host prefix
                line = line.replace(f"-L{pfx}/lib", "").replace(f"-I{pfx}/include", "")
            out_lines.append(line)
    open(path, "w", encoding="utf-8").write("\n".join(out_lines) + "\n")
PY
}

build_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local cpu_family="aarch64"
    local min_ver="11.0"
    local extra_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        cpu_family="x86_64"
        min_ver="10.15"
        extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    verify_sysroot_prereqs "$arch"

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local stage="$BUILD_ROOT/wpe-deps-$arch"
    local work="$DEPS_ROOT/build-$arch"
    local sysroot_pc="$DEPS_ROOT/sysroot-pc-$arch"
    local cross_file="$work/meson-cross.ini"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$stage"
    fi

    mkdir -p "$work" "$stage/lib/pkgconfig" "$stage/lib/gio/modules" "$stage/include"
    generate_sysroot_pc "$arch"
    write_meson_cross_file "$arch" "$clang_arch" "$cpu_family" "$min_ver" "$cross_file"

    # Strictly isolate pkg-config from /opt/homebrew
    export PKG_CONFIG_LIBDIR="$stage/lib/pkgconfig:$sysroot_pc"
    unset PKG_CONFIG_PATH || true

    echo "================================================================"
    echo "=== Building WPE WebKit 2.54.5 minimal deps for $arch ($clang_arch) ==="
    echo "================================================================"

    # 1. pcre2 (BSD-3-Clause) via CMake + Ninja
    echo "--- [$arch] 1/5: pcre2 ${PCRE2_VER} (BSD-3-Clause) ---"
    local pcre2_build="$work/pcre2"
    if [ ! -f "$pcre2_build/build.ninja" ] || [ "$CLEAN_BUILD" -eq 1 ]; then
        cmake -S "$DEPS_ROOT/src/pcre2-${PCRE2_VER}" -B "$pcre2_build" \
            -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_SYSTEM_NAME=Darwin \
            -DCMAKE_SYSTEM_PROCESSOR="$clang_arch" \
            -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET="$min_ver" \
            -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
            -DCMAKE_C_COMPILER=/usr/bin/clang \
            -DCMAKE_C_COMPILER_LAUNCHER="$CCACHE" \
            -DCMAKE_C_FLAGS="$extra_cflags -O2" \
            -DCMAKE_INSTALL_PREFIX="$stage" \
            -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
            -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON \
            -DBUILD_SHARED_LIBS=ON \
            -DBUILD_STATIC_LIBS=OFF \
            -DPCRE2_BUILD_PCRE2_8=ON \
            -DPCRE2_BUILD_PCRE2_16=OFF \
            -DPCRE2_BUILD_PCRE2_32=OFF \
            -DPCRE2_SUPPORT_JIT=OFF \
            -DPCRE2_SUPPORT_UNICODE=ON \
            -DPCRE2_BUILD_PCRE2GREP=OFF \
            -DPCRE2_BUILD_TESTS=OFF
    fi
    ninja -C "$pcre2_build" -j"$JOBS"
    ninja -C "$pcre2_build" install

    # 2. libpsl (MIT, required by libsoup 3.6) via Meson + Ninja
    echo "--- [$arch] 2/5: libpsl ${LIBPSL_VER} (MIT) ---"
    local psl_build="$work/libpsl"
    if [ ! -f "$psl_build/build.ninja" ] || [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$psl_build"
        run_meson setup "$psl_build" "$DEPS_ROOT/src/libpsl-${LIBPSL_VER}" \
            --cross-file "$cross_file" \
            --prefix="$stage" \
            --libdir=lib \
            --buildtype=release \
            --default-library=shared \
            -Druntime=no \
            -Dbuiltin=true \
            -Ddocs=false \
            -Dtests=false
    fi
    ninja -C "$psl_build" -j"$JOBS"
    ninja -C "$psl_build" install

    # 3. GLib / GIO / GObject / GModule (LGPL-2.1) via Meson + Ninja
    echo "--- [$arch] 3/5: GLib / GIO ${GLIB_VER} (LGPL-2.1) ---"
    local glib_build="$work/glib"
    if [ ! -f "$glib_build/build.ninja" ] || [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$glib_build"
        run_meson setup "$glib_build" "$DEPS_ROOT/src/glib-${GLIB_VER}" \
            --cross-file "$cross_file" \
            --prefix="$stage" \
            --libdir=lib \
            --buildtype=release \
            --default-library=shared \
            -Dproxy-libintl:default_library=static \
            -Dgio_module_dir=/usr/lib/gio/modules \
            -Dtests=false \
            -Dinstalled_tests=false \
            -Dman-pages=disabled \
            -Ddocumentation=false \
            -Ddtrace=disabled \
            -Dsystemtap=disabled \
            -Dsysprof=disabled \
            -Dintrospection=disabled \
            -Dnls=disabled \
            -Dlibelf=disabled \
            -Dselinux=disabled \
            -Dlibmount=disabled \
            -Dxattr=false
    fi
    ninja -C "$glib_build" -j"$JOBS"
    rm -rf "$work/glib-dest"
    DESTDIR="$work/glib-dest" ninja -C "$glib_build" install
    cp -a "$work/glib-dest$stage/." "$stage/"

    # Normalize staged GLib/pcre2/libpsl dylibs before downstream link so
    # glib-networking and libsoup record clean /usr/lib/<soname> paths.
    for d in "$stage"/lib/lib*.dylib; do
        [ -f "$d" ] && [ ! -L "$d" ] || continue
        fixup_macho "$d" "/usr/lib" "$stage"
    done

    # 4. glib-networking (LGPL-2.1, OpenSSL ONLY, zero GnuTLS) via Meson + Ninja
    echo "--- [$arch] 4/5: glib-networking ${GLIB_NET_VER} (LGPL-2.1, OpenSSL only) ---"
    local gnet_build="$work/glib-networking"
    if [ ! -f "$gnet_build/build.ninja" ] || [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$gnet_build"
        run_meson setup "$gnet_build" "$DEPS_ROOT/src/glib-networking-${GLIB_NET_VER}" \
            --cross-file "$cross_file" \
            --prefix="$stage" \
            --libdir=lib \
            --buildtype=release \
            -Dopenssl=enabled \
            -Dgnutls=disabled \
            -Dlibproxy=disabled \
            -Dgnome_proxy=disabled \
            -Denvironment_proxy=enabled \
            -Dinstalled_tests=false
    fi
    ninja -C "$gnet_build" -j"$JOBS"
    DESTDIR="$work/gnet-dest" ninja -C "$gnet_build" install
    # Copy GIO modules from DESTDIR (/usr/lib/gio/modules) into stage
    mkdir -p "$stage/lib/gio/modules"
    find "$work/gnet-dest" -type f \( -name 'libgio*.so' -o -name 'libgio*.dylib' \) -exec cp -f {} "$stage/lib/gio/modules/" \;

    # 5. libsoup 3 (LGPL-2.1) via Meson + Ninja
    echo "--- [$arch] 5/5: libsoup ${LIBSOUP_VER} (LGPL-2.1) ---"
    local soup_build="$work/libsoup"
    if [ ! -f "$soup_build/build.ninja" ] || [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$soup_build"
        run_meson setup "$soup_build" "$DEPS_ROOT/src/libsoup-${LIBSOUP_VER}" \
            --cross-file "$cross_file" \
            --prefix="$stage" \
            --libdir=lib \
            --buildtype=release \
            --default-library=shared \
            -Dgssapi=disabled \
            -Dbrotli=disabled \
            -Dsysprof=disabled \
            -Dntlm=disabled \
            -Dintrospection=disabled \
            -Dvapi=disabled \
            -Ddocs=disabled \
            -Dtests=false \
            -Dinstalled_tests=false \
            -Dtls_check=false \
            -Dpkcs11_tests=disabled \
            -Dautobahn=disabled
    fi
    ninja -C "$soup_build" -j"$JOBS"
    ninja -C "$soup_build" install

    # Fixup ALL staged dylibs and GIO modules
    echo "--- [$arch] Normalizing Mach-O install_names & staging into sysroot-$arch ---"
    mkdir -p "$sysroot/usr/lib/gio/modules"

    local staged_bins=()
    for d in "$stage"/lib/lib*.dylib; do
        [ -e "$d" ] || continue
        local base
        base=$(basename "$d")
        # Guard: NEVER overwrite pre-existing sysroot libraries
        case "$base" in
            libffi*|libnghttp2*|libssl*|libcrypto*|libsqlite3*|libxml2*|libz.*|libiconv*|libicu*)
                echo "FAIL [$arch]: duplicate vendored sysroot library detected: $base" >&2
                exit 1
                ;;
        esac
        if [ -L "$d" ]; then
            cp -a "$d" "$sysroot/usr/lib/$base"
        else
            fixup_macho "$d" "/usr/lib" "$stage"
            cp -f "$d" "$sysroot/usr/lib/$base"
            staged_bins+=("$sysroot/usr/lib/$base")
        fi
    done

    for m in "$stage"/lib/gio/modules/libgio*.so "$stage"/lib/gio/modules/libgio*.dylib; do
        [ -f "$m" ] || continue
        local mbase
        mbase=$(basename "$m")
        fixup_macho "$m" "/usr/lib/gio/modules" "$stage"
        cp -f "$m" "$sysroot/usr/lib/gio/modules/$mbase"
        staged_bins+=("$sysroot/usr/lib/gio/modules/$mbase")
    done

    # Make all .pc files relocatable and free of /opt/homebrew leaks
    make_relocatable_pcs "$stage"

    # Mandatory verify-bin.sh hygiene check on every staged .dylib & GIO module
    echo "--- [$arch] Running verify-bin.sh on ${#staged_bins[@]} staged binaries ---"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$arch" "${staged_bins[@]}"

    # Extra check: confirm zero GnuTLS references anywhere in staged binaries
    for b in "${staged_bins[@]}"; do
        if otool -L "$b" | grep -qi "gnutls"; then
            echo "FAIL [$arch]: forbidden GnuTLS dependency in $b" >&2
            exit 1
        fi
    done
    echo "=== [$arch] WPE WebKit 2.54.5 minimal deps DONE (${#staged_bins[@]} binaries verified) ==="
}

fetch_and_patch_sources

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_arch amd64
fi

echo "=== build-wpewebkit-deps.sh DONE (arch=$ARCH_MODE) ==="
