#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-symbols.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS Symbols.framework (APP-COTEDITOR-SYMBOLS-1).
#
# Usage:
#   sh tools/build-symbols.sh [--arch arm64|amd64|x86_64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|x86_64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|x86_64|both]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    x86_64) ARCH_MODE="amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|x86_64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-${BUILD_ROOT:-$PARENT/build}}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
SYM_ROOT="$ROOT/Frameworks/Symbols"

[ -f "$SYM_ROOT/Symbols.swift" ] || { echo "FAIL: missing $SYM_ROOT/Symbols.swift" >&2; exit 1; }
[ -f "$SYM_ROOT/Info.plist" ] || { echo "FAIL: missing $SYM_ROOT/Info.plist" >&2; exit 1; }

acquire_lock() {
    mkdir -p "$(dirname "$LOCK")"
    _i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        _i=$((_i + 1))
        if [ "$_i" -gt 120 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

rewrite_deps() {
    _dylib="$1"
    for _dep in \
        libswiftCore.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib
    do
        install_name_tool -change "@rpath/$_dep" "/usr/lib/swift/$_dep" "$_dylib" 2>/dev/null || true
    done
    codesign -f -s - "$_dylib" 2>/dev/null || true
}

verify_dylib() {
    _dylib="$1"
    _expected_arch="$2"
    _expected_id="$3"
    _verify_arch="$_expected_arch"
    if [ "$_verify_arch" = "x86_64" ]; then
        _verify_arch="amd64"
    fi

    _got_arch=$(lipo -archs "$_dylib")
    [ "$_got_arch" = "$_expected_arch" ] || { echo "FAIL: $_dylib arch=$_got_arch != $_expected_arch" >&2; exit 1; }
    _got_id=$(otool -D "$_dylib" | tail -n +2 | head -n 1)
    [ "$_got_id" = "$_expected_id" ] || { echo "FAIL: $_dylib id=$_got_id != $_expected_id" >&2; exit 1; }
    if otool -L "$_dylib" | tail -n +2 | grep -qE "homebrew|/usr/local|/Users/|@rpath|/Library/Developer|/Applications/Xcode"; then
        echo "FAIL: $_dylib has forbidden linkage:" >&2
        otool -L "$_dylib" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_verify_arch" "$_dylib"
}

build_arch() {
    _arch="$1"
    _sysroot="$BUILD/sysroot-$_arch"
    _objdir="$BUILD/obj-symbols-$_arch"
    _sdk_stage="$BUILD/sdk-edenos-$_arch"

    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _swift_sys="$_sysroot/usr/lib/swift"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-symbols][$_arch] Building Symbols.framework ($_target)"

    # 1. Compile Swift Symbols module with library evolution enabled
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name Symbols \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -emit-module -emit-module-path "$_objdir/Symbols.swiftmodule" \
        -emit-module-interface-path "$_objdir/Symbols.swiftinterface" \
        -c "$SYM_ROOT/Symbols.swift" \
        -o "$_objdir/Symbols.o"

    # 2. Link Symbols.framework dylib against EdenOS Swift stdlib
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/Symbols.framework/Versions/A/Symbols \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/Symbols.o" \
        "$_swift_sys/libswiftCore.dylib" \
        -lSystem \
        -o "$_objdir/Symbols"

    rewrite_deps "$_objdir/Symbols"
    verify_dylib "$_objdir/Symbols" "$_slice_arch" "/System/Library/Frameworks/Symbols.framework/Versions/A/Symbols"

    # 3. Stage into sysroot and sdk-edenos
    _fw_dir="$_sysroot/System/Library/Frameworks/Symbols.framework"
    _sdk_fw_dir="$_sdk_stage/System/Library/Frameworks/Symbols.framework"
    _mod_sdk="$_sdk_fw_dir/Versions/A/Modules/Symbols.swiftmodule"

    echo "==> [build-symbols][$_arch] Staging into $_sysroot and $_sdk_stage"
    acquire_lock
    trap release_lock EXIT

    if [ -L "$_sdk_fw_dir" ]; then
        rm -f "$_sdk_fw_dir"
    fi

    mkdir -p "$_fw_dir/Versions/A/Resources" \
             "$_fw_dir/Versions/A/Modules/Symbols.swiftmodule" \
             "$_mod_sdk"

    cp -f "$_objdir/Symbols" "$_fw_dir/Versions/A/Symbols"
    cp -f "$SYM_ROOT/Info.plist" "$_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$_objdir/Symbols.swiftmodule" "$_fw_dir/Versions/A/Modules/Symbols.swiftmodule/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/Symbols.swiftinterface" "$_fw_dir/Versions/A/Modules/Symbols.swiftmodule/${_slice_arch}-apple-macos.swiftinterface"
    cp -f "$_objdir/Symbols.swiftmodule" "$_mod_sdk/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/Symbols.swiftinterface" "$_mod_sdk/${_slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Symbols "$_fw_dir/Symbols"
    ln -sfn Versions/Current/Resources "$_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$_fw_dir/Modules"

    ln -sfn A "$_sdk_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Modules "$_sdk_fw_dir/Modules"

    release_lock
    trap - EXIT

    # 4. Audit all 6 coteditor Symbols ABI symbols
    echo "==> [build-symbols][$_arch] Auditing 6 exported ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s7Symbols12SymbolEffectP13configurationAA0bC13ConfigurationVvgTj' \
        '_$s7Symbols19SymbolEffectOptionsV7defaultACvgZ' \
        '_$s7Symbols19SymbolEffectOptionsVMa' \
        '_$s7Symbols21DisappearSymbolEffectVAA0cD0AAMc' \
        '_$s7Symbols21DisappearSymbolEffectVACycfC' \
        '_$s7Symbols21DisappearSymbolEffectVMa'
    do
        if nm -gU "$_fw_dir/Versions/A/Symbols" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] Symbols.framework missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-SYMBOLS-PASS [$_arch] symbols=${_found}/6"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SYMBOLS-ALL-PASS arches=arm64,amd64"
        ;;
esac
