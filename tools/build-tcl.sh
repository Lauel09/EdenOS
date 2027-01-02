#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-tcl.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream Tcl (Tcl/Tk BSD-style license) installed as
# /System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl (8.5 C ABI compatible).
#
# Usage: tools/build-tcl.sh [--arch arm64|amd64|both] [--clean]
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
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
TCL_SRC="$UPSTREAM_DIR/tcl"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

TCL_REPO="https://github.com/tcltk/tcl.git"
TCL_TAG="core-8-6-16"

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

fetch_source() {
    mkdir -p "$UPSTREAM_DIR"
    if [ ! -f "$TCL_SRC/unix/configure" ]; then
        echo "[fetch] Cloning upstream Tcl ${TCL_TAG} (Tcl BSD-style license)..."
        rm -rf "$TCL_SRC"
        git clone --depth 1 --branch "$TCL_TAG" "$TCL_REPO" "$TCL_SRC"
    else
        echo "[fetch] Using cached upstream Tcl at $TCL_SRC"
    fi
}

verify_dylib() {
    local dylib="$1" want_arch="$2" want_id="$3"
    local got_arch got_id
    got_arch=$(lipo -archs "$dylib" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: $dylib lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    got_id=$(otool -D "$dylib" | tail -n 1)
    if [ "$got_id" != "$want_id" ]; then
        echo "FAIL: $dylib install_name='$got_id' expected='$want_id'" >&2
        exit 1
    fi
    if otool -L "$dylib" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: $dylib has forbidden /opt/homebrew or /usr/local linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
    printf "  OK  %-55s arch=%s id=%s\n" "${dylib#$BUILD_ROOT/}" "$got_arch" "$got_id"
}

install_framework() {
    local dst_frameworks="$1" dylib="$2" stage="$3" arch_tag="$4"
    local fw="$dst_frameworks/Tcl.framework"
    local ver="$fw/Versions/8.5"

    rm -rf "$fw"
    mkdir -p "$ver/Headers" "$ver/Resources/Scripts"

    cp -f "$dylib" "$ver/Tcl"
    chmod 0755 "$ver/Tcl"

    # Copy public Tcl headers
    for hdr in tcl.h tclDecls.h tclPlatDecls.h tclTomMath.h tclTomMathDecls.h; do
        if [ -f "$stage/include/$hdr" ]; then
            cp -f "$stage/include/$hdr" "$ver/Headers/$hdr"
        fi
    done

    # Copy Tcl runtime scripts (init.tcl, etc.)
    if [ -d "$stage/lib/tcl8.6" ]; then
        cp -Rf "$stage/lib/tcl8.6/." "$ver/Resources/Scripts/"
    fi

    # Info.plist
    cat > "$ver/Resources/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key><string>English</string>
    <key>CFBundleExecutable</key><string>Tcl</string>
    <key>CFBundleIdentifier</key><string>com.tcltk.tcllibrary</string>
    <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
    <key>CFBundleName</key><string>Tcl</string>
    <key>CFBundlePackageType</key><string>FMWK</string>
    <key>CFBundleShortVersionString</key><string>8.5.9</string>
    <key>CFBundleVersion</key><string>8.5.9</string>
</dict>
</plist>
PLIST

    # Standard macOS framework symlinks
    ln -sf "8.5" "$fw/Versions/Current"
    ln -sf "Versions/Current/Tcl" "$fw/Tcl"
    ln -sf "Versions/Current/Headers" "$fw/Headers"
    ln -sf "Versions/Current/Resources" "$fw/Resources"
}

build_arch() {
    local arch="$1"
    local clang_arch extra_flags host_triple
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags=""
        host_triple="aarch64-apple-darwin"
    else
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
        host_triple="x86_64-apple-darwin"
    fi

    local sysroot="$BUILD_ROOT/sysroot-${arch}"
    local bdir="$BUILD_ROOT/tcl-build-${arch}"
    local stage="$BUILD_ROOT/tcl-stage-${arch}"

    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$bdir" "$stage"; fi
    mkdir -p "$bdir" "$stage"

    local cflags="-arch ${clang_arch} -isysroot ${HOST_SDK} -mmacosx-version-min=10.15 -O2 -fPIC ${extra_flags}"
    local ldflags="-arch ${clang_arch} -isysroot ${HOST_SDK} -mmacosx-version-min=10.15"

    echo "[build] Tcl.framework (${arch} / ${clang_arch})..."
    (
        cd "$bdir"
        if [ ! -f Makefile ]; then
            CC="clang" \
            CFLAGS="$cflags" \
            LDFLAGS="$ldflags" \
            ac_cv_func_strtod=yes \
            tcl_cv_strtod_buggy=ok \
            tcl_cv_strtod_unbroken=ok \
            "$TCL_SRC/unix/configure" \
                --host="$host_triple" \
                --prefix="/System/Library/Frameworks/Tcl.framework/Versions/8.5" \
                --libdir="/System/Library/Frameworks/Tcl.framework/Versions/8.5/Resources/Scripts" \
                --enable-shared \
                --enable-threads \
                --enable-64bit \
                --disable-corefoundation \
                --disable-framework \
                --disable-dtrace
        fi

        # Build libtcl8.6.dylib (and skip bundled packages that aren't needed for core Tcl)
        make -j"$JOBS" binaries libraries
        make install-binaries install-libraries install-headers DESTDIR="$stage"
    )

    # Locate built dylib inside stage
    local built_dylib="$bdir/libtcl8.6.dylib"
    if [ ! -f "$built_dylib" ]; then
        echo "FAIL: $built_dylib not found after build" >&2
        exit 1
    fi

    # Re-link exact libtcl8.6.dylib objects with exact framework install_name,
    # compatibility_version 8.5.0, current_version 8.5.9, and sysroot libz.1.dylib.
    local final_dylib="$bdir/Tcl"
    local objs
    objs=$(make -C "$bdir" -s -f Makefile -f - print-objs <<'MK'
print-objs:
	@echo $(OBJS)
MK
)
    (
        cd "$bdir"
        clang -arch "$clang_arch" -isysroot "$HOST_SDK" -mmacosx-version-min=10.15 \
            -dynamiclib \
            -install_name /System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl \
            -compatibility_version 8.5.0 -current_version 8.5.9 \
            -o "$final_dylib" $objs \
            "$sysroot/usr/lib/libz.1.dylib" -lpthread -lm
    )
    codesign -s - --force "$final_dylib"

    verify_dylib "$final_dylib" "$clang_arch" "/System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl"

    # Prepare normalized stage dir for install_framework
    local norm_stage="$bdir/norm-stage"
    rm -rf "$norm_stage"
    mkdir -p "$norm_stage/include" "$norm_stage/lib/tcl8.6"
    cp -Rf "$stage/System/Library/Frameworks/Tcl.framework/Versions/8.5/include/." "$norm_stage/include/"
    cp -Rf "$stage/System/Library/Frameworks/Tcl.framework/Versions/8.5/lib/tcl8.6/." "$norm_stage/lib/tcl8.6/"

    # Install Tcl.framework and ensure init.tcl is found at both Resources/Scripts and lib/tcl8.6
    install_framework "$sysroot/System/Library/Frameworks" "$final_dylib" "$norm_stage" "$arch"
    mkdir -p "$sysroot/System/Library/Frameworks/Tcl.framework/Versions/8.5/lib"
    ln -sf "../Resources/Scripts" "$sysroot/System/Library/Frameworks/Tcl.framework/Versions/8.5/lib/tcl8.6"

    local sdk_dir="${EDEN_SDKROOT:-${SDK_DIR:-}}"
    if [ -z "$sdk_dir" ]; then
        if [ "$arch" = "arm64" ]; then
            sdk_dir="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
        else
            sdk_dir="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        fi
    fi
    if [ "$arch" = "amd64" ] && { [ -L "$sdk_dir" ] || [ ! -d "$sdk_dir/usr/include" ]; }; then
        echo "FAIL: amd64 SDK missing or symlinked at $sdk_dir (refusing to fall back to arm64)" >&2
        exit 1
    fi
    if [ -d "$sdk_dir" ]; then
        install_framework "$sdk_dir/System/Library/Frameworks" "$final_dylib" "$norm_stage" "$arch"
        mkdir -p "$sdk_dir/System/Library/Frameworks/Tcl.framework/Versions/8.5/lib"
        ln -sf "../Resources/Scripts" "$sdk_dir/System/Library/Frameworks/Tcl.framework/Versions/8.5/lib/tcl8.6"
    fi
}

fetch_source
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-tcl.sh (${ARCH_MODE}) completed."
