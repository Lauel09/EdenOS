#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-coretransferable.sh: Reproducible dual-arch (arm64 + amd64)
# builder/stager for EdenOS CoreTransferable.framework
# (APP-COTEDITOR-CORETRANSFERABLE-1).
#
# Usage:
#   sh tools/build-coretransferable.sh [--arch arm64|amd64|x86_64|both]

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
CT_ROOT="$ROOT/Frameworks/CoreTransferable"

[ -f "$CT_ROOT/CoreTransferable.swift" ] || { echo "FAIL: missing $CT_ROOT/CoreTransferable.swift" >&2; exit 1; }
[ -f "$CT_ROOT/Info.plist" ] || { echo "FAIL: missing $CT_ROOT/Info.plist" >&2; exit 1; }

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
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
        libswiftUniformTypeIdentifiers.dylib \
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
    _objdir="$BUILD/obj-coretransferable-$_arch"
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
    _eden_fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _eden_combine_fw="$_sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    _eden_uti_fw="$_sysroot/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftFoundation.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftFoundation.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCoreFoundation.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCoreFoundation.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftUniformTypeIdentifiers.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftUniformTypeIdentifiers.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswift_Concurrency.dylib" ] || { echo "FAIL: missing $_swift_sys/libswift_Concurrency.dylib" >&2; exit 1; }
    [ -f "$_eden_fdn_fw" ] || { echo "FAIL: missing $_eden_fdn_fw" >&2; exit 1; }
    [ -f "$_eden_combine_fw" ] || { echo "FAIL: missing $_eden_combine_fw" >&2; exit 1; }
    [ -f "$_eden_uti_fw" ] || { echo "FAIL: missing $_eden_uti_fw" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-coretransferable][$_arch] Building CoreTransferable.framework ($_target)"

    # 1. Compile Swift CoreTransferable module with library evolution enabled
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name CoreTransferable \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -emit-module -emit-module-path "$_objdir/CoreTransferable.swiftmodule" \
        -emit-module-interface-path "$_objdir/CoreTransferable.swiftinterface" \
        -c "$CT_ROOT/CoreTransferable.swift" \
        -o "$_objdir/CoreTransferable.o"

    # 2. Link CoreTransferable.framework dylib against EdenOS Foundation, Combine, UTType & Swift stdlib
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/CoreTransferable.o" \
        "$_eden_fdn_fw" \
        "$_eden_combine_fw" \
        "$_eden_uti_fw" \
        "$_swift_sys/libswiftCore.dylib" \
        "$_swift_sys/libswiftDarwin.dylib" \
        "$_swift_sys/libswiftDispatch.dylib" \
        "$_swift_sys/libswiftObjectiveC.dylib" \
        "$_swift_sys/libswiftCoreFoundation.dylib" \
        "$_swift_sys/libswiftFoundation.dylib" \
        "$_swift_sys/libswiftUniformTypeIdentifiers.dylib" \
        "$_swift_sys/libswift_Concurrency.dylib" \
        -lobjc -lSystem \
        -o "$_objdir/CoreTransferable"

    rewrite_deps "$_objdir/CoreTransferable"
    verify_dylib "$_objdir/CoreTransferable" "$_slice_arch" "/System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable"

    # 3. Stage into sysroot and sdk-edenos
    _fw_dir="$_sysroot/System/Library/Frameworks/CoreTransferable.framework"
    _sdk_fw_dir="$_sdk_stage/System/Library/Frameworks/CoreTransferable.framework"
    _mod_sdk="$_sdk_fw_dir/Versions/A/Modules/CoreTransferable.swiftmodule"

    echo "==> [build-coretransferable][$_arch] Staging into $_sysroot and $_sdk_stage"
    acquire_lock
    trap release_lock EXIT

    if [ -L "$_sdk_fw_dir" ]; then
        rm -f "$_sdk_fw_dir"
    fi

    mkdir -p "$_fw_dir/Versions/A/Resources" \
             "$_fw_dir/Versions/A/Modules/CoreTransferable.swiftmodule" \
             "$_mod_sdk"

    cp -f "$_objdir/CoreTransferable" "$_fw_dir/Versions/A/CoreTransferable"
    cp -f "$CT_ROOT/Info.plist" "$_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$_objdir/CoreTransferable.swiftmodule" "$_fw_dir/Versions/A/Modules/CoreTransferable.swiftmodule/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/CoreTransferable.swiftinterface" "$_fw_dir/Versions/A/Modules/CoreTransferable.swiftmodule/${_slice_arch}-apple-macos.swiftinterface"
    cp -f "$_objdir/CoreTransferable.swiftmodule" "$_mod_sdk/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/CoreTransferable.swiftinterface" "$_mod_sdk/${_slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/Current/CoreTransferable "$_fw_dir/CoreTransferable"
    ln -sfn Versions/Current/Resources "$_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$_fw_dir/Modules"

    ln -sfn A "$_sdk_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Modules "$_sdk_fw_dir/Modules"

    release_lock
    trap - EXIT

    # 4. Audit all 23 coteditor CoreTransferable ABI symbols
    echo "==> [build-coretransferable][$_arch] Auditing 23 exported ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s10Foundation3URLV16CoreTransferable0D0ADMc' \
        '_$s14Representation16CoreTransferable0C0PTl' \
        '_$s16CoreTransferable0B0Mp' \
        '_$s16CoreTransferable0B0P14RepresentationAC_AA08TransferC0Tn' \
        '_$s16CoreTransferable0B0P22transferRepresentation0D0QzvgZTq' \
        '_$s16CoreTransferable18FileRepresentationV19exportedContentType24shouldAllowToOpenInPlace9exportingACyxG07UniformG11Identifiers6UTTypeV_SbAA015SentTransferredC0VxYaYbKctcfC' \
        '_$s16CoreTransferable18FileRepresentationVMa' \
        '_$s16CoreTransferable18FileRepresentationVMn' \
        '_$s16CoreTransferable18FileRepresentationVyxGAA08TransferD0AAMc' \
        '_$s16CoreTransferable19ProxyRepresentationV9exportingACyxq_Gq_xYbKc_tcfC' \
        '_$s16CoreTransferable19ProxyRepresentationVMn' \
        '_$s16CoreTransferable19SentTransferredFileV_022allowAccessingOriginalE0AC10Foundation3URLV_SbtcfC' \
        '_$s16CoreTransferable21CodableRepresentationV3for11contentTypeACyx10Foundation11JSONEncoderCAF11JSONDecoderCGxm_07UniformG11Identifiers6UTTypeVtcAHRs_AJRs0_rlufC' \
        '_$s16CoreTransferable21CodableRepresentationVMn' \
        '_$s16CoreTransferable21CodableRepresentationVyxq_q0_GAA08TransferD0AAMc' \
        '_$s16CoreTransferable22TransferRepresentationMp' \
        '_$s16CoreTransferable22TransferRepresentationPAAE17suggestedFileNameyQrSSSg4ItemQzYbcF' \
        '_$s16CoreTransferable22TransferRepresentationPAAE17suggestedFileNameyQrSSSg4ItemQzYbcFQOMQ' \
        '_$s16CoreTransferable27TupleTransferRepresentationVMn' \
        '_$s16CoreTransferable27TupleTransferRepresentationVyACyxq_Gq_cfC' \
        '_$s16CoreTransferable27TupleTransferRepresentationVyxq_GAA0dE0AAMc' \
        '_$s16CoreTransferable29TransferRepresentationBuilderV15buildExpressionyAA07CodableD0Vyxqd__qd_0_GAGSeRzSERz7Combine15TopLevelEncoderRd__AH0jK7DecoderRd_0_10Foundation4DataV6OutputRtd__AM5InputRtd_0_r0_lFZ' \
        '_$sSS16CoreTransferable0B0AAMc'
    do
        if nm -gU "$_fw_dir/Versions/A/CoreTransferable" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] CoreTransferable.framework missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-CORETRANSFERABLE-PASS [$_arch] symbols=${_found}/23"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-CORETRANSFERABLE-ALL-PASS arches=arm64,amd64"
        ;;
esac
