#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# build-libffi.sh -- Build in-tree libffi (BSD/lib/libffi, libffi-3.4.6 MIT)
# for arm64 and amd64 and stage /usr/lib/libffi.dylib plus public headers.
set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "${BUILD_ROOT:-${EDEN_BUILD_DIR:-$ROOT/../build}}" && pwd -P)
SRC="$ROOT/BSD/lib/libffi"
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}
ARCH_MODE="both"
CLEAN=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) shift; ARCH_MODE=${1:-}; ;;
        --arch=*) ARCH_MODE=${1#--arch=} ;;
        --clean) CLEAN=1 ;;
        -h|--help) echo "usage: $0 [--arch arm64|amd64|x86_64|both] [--clean]"; exit 0 ;;
        *) echo "usage: $0 [--arch arm64|amd64|x86_64|both] [--clean]" >&2; exit 2 ;;
    esac
    shift
done
case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    x86_64) ARCHES="amd64" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

build_one() {
    _arch="$1"
    eden_toolchain_init "$_arch"
    _work="$BUILD_ROOT/libffi-build-$_arch"
    _sys="$BUILD_ROOT/sysroot-$_arch"
    _sdk="$EDEN_SDKROOT"
    if [ "$CLEAN" = 1 ]; then
        rm -rf "$_work"
    fi
    mkdir -p "$_work"
    _wrap="$_work/cc"
    if [ "$_arch" = arm64 ]; then
        _cpu=""
        _host="aarch64-apple-darwin"
        _archflag="arm64"
    else
        _cpu="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _host="x86_64-apple-darwin"
        _archflag="x86_64"
    fi
    cat > "$_wrap" <<EOF
#!/bin/sh
exec "$EDEN_CC" --target=$_host -arch $_archflag $_cpu -mmacosx-version-min=10.15 -isysroot "$_sdk" -I"$_sys/usr/include" -L"$_sys/usr/lib" -F"$_sys/System/Library/Frameworks" "\$@"
EOF
    chmod 755 "$_wrap"
    if [ ! -f "$_work/build/Makefile" ]; then
        mkdir -p "$_work/build"
        (cd "$_work/build" && "$SRC/configure" \
            --host="$_host" --build="$_host" \
            CC="$_wrap" AR="$EDEN_AR" RANLIB="$EDEN_RANLIB" \
            --disable-docs --disable-multi-os-directory \
            --disable-static --enable-shared --prefix=/usr \
            > "$_work/configure.log" 2>&1) || {
            tail -80 "$_work/configure.log" >&2
            echo "FAIL: libffi configure ($_arch)" >&2
            exit 1
        }
    fi
    make -C "$_work/build" -j"$JOBS" > "$_work/make.log" 2>&1 || {
        tail -100 "$_work/make.log" >&2
        echo "FAIL: libffi build ($_arch)" >&2
        exit 1
    }
    mkdir -p "$_sys/usr/lib" "$_sys/usr/include/ffi" "$_sdk/usr/include/ffi" 2>/dev/null || true
    cp -f "$_work/build/.libs/libffi.8.dylib" "$_sys/usr/lib/libffi.8.dylib"
    ln -sfn libffi.8.dylib "$_sys/usr/lib/libffi.dylib"
    cp -f "$_work/build/include/ffi.h" "$_sys/usr/include/ffi/ffi.h"
    cp -f "$_work/build/include/ffitarget.h" "$_sys/usr/include/ffi/ffitarget.h"
    if [ -d "$_sdk/usr/include" ]; then
        cp -f "$_work/build/include/ffi.h" "$_sdk/usr/include/ffi/ffi.h"
        cp -f "$_work/build/include/ffitarget.h" "$_sdk/usr/include/ffi/ffitarget.h"
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_sys/usr/lib/libffi.8.dylib"
    echo "  OK  libffi ($_arch) -> $_sys/usr/lib/libffi.dylib"
}

for a in $ARCHES; do build_one "$a"; done
