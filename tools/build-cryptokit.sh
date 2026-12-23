#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-cryptokit.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS CryptoKit.framework (OpenSSL 3 backed, APP-ITERM2-CRYPTOKIT-1).
#
# Usage:
#   sh tools/build-cryptokit.sh [--arch arm64|amd64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both]"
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
CK_ROOT="$ROOT/Frameworks/CryptoKit"

[ -f "$CK_ROOT/CKOpenSSLBridge.c" ] || { echo "FAIL: missing $CK_ROOT/CKOpenSSLBridge.c" >&2; exit 1; }
[ -f "$CK_ROOT/CryptoKit.swift" ] || { echo "FAIL: missing $CK_ROOT/CryptoKit.swift" >&2; exit 1; }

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
        libswiftCoreGraphics.dylib \
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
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
    if ! otool -L "$_dylib" | tail -n +2 | grep -qF "/usr/lib/libcrypto.3.dylib"; then
        echo "FAIL: $_dylib missing /usr/lib/libcrypto.3.dylib linkage" >&2
        otool -L "$_dylib" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_verify_arch" "$_dylib"
}

build_arch() {
    _arch="$1"
    _sysroot="$BUILD/sysroot-$_arch"
    _objdir="$BUILD/obj-cryptokit-$_arch"
    _sdk_stage="$BUILD/sdk-edenos-$_arch"

    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _target="arm64-apple-macos14.0"
        _cc_extra=""
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _swift_sys="$_sysroot/usr/lib/swift"
    _libcrypto="$_sysroot/usr/lib/libcrypto.3.dylib"
    _openssl_inc="$_sysroot/usr/include"
    _eden_fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftFoundation.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftFoundation.dylib" >&2; exit 1; }
    [ -f "$_libcrypto" ] || { echo "FAIL: missing $_libcrypto" >&2; exit 1; }
    [ -f "$_openssl_inc/openssl/evp.h" ] || { echo "FAIL: missing $_openssl_inc/openssl/evp.h" >&2; exit 1; }
    [ -f "$_eden_fdn_fw" ] || { echo "FAIL: missing $_eden_fdn_fw" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-cryptokit][$_arch] Building CryptoKit.framework ($_target)"

    # 1. Compile OpenSSL 3 C bridge against EdenOS sysroot headers
    # shellcheck disable=SC2086
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $_cc_extra \
        -Wall -Wextra -Werror \
        -I"$_openssl_inc" \
        -I"$CK_ROOT" \
        -c "$CK_ROOT/CKOpenSSLBridge.c" \
        -o "$_objdir/CKOpenSSLBridge.o"

    # 2. Compile Swift CryptoKit module with library evolution enabled
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name CryptoKit \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -I "$CK_ROOT" \
        -emit-module -emit-module-path "$_objdir/CryptoKit.swiftmodule" \
        -emit-module-interface-path "$_objdir/CryptoKit.swiftinterface" \
        -c "$CK_ROOT/CryptoKit.swift" \
        -o "$_objdir/CryptoKit.o"

    # 3. Link CryptoKit.framework dylib against EdenOS libcrypto.3.dylib & Swift stdlib
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/CryptoKit.o" \
        "$_objdir/CKOpenSSLBridge.o" \
        "$_libcrypto" \
        "$_swift_sys/libswiftCore.dylib" \
        "$_swift_sys/libswiftDarwin.dylib" \
        "$_swift_sys/libswiftDispatch.dylib" \
        "$_swift_sys/libswiftObjectiveC.dylib" \
        "$_swift_sys/libswiftCoreFoundation.dylib" \
        "$_swift_sys/libswiftFoundation.dylib" \
        "$_eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$_objdir/CryptoKit"

    rewrite_deps "$_objdir/CryptoKit"
    verify_dylib "$_objdir/CryptoKit" "$_slice_arch" "/System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit"

    # 4. Stage into sysroot and sdk-edenos
    _fw_dir="$_sysroot/System/Library/Frameworks/CryptoKit.framework"
    _sdk_fw_dir="$_sdk_stage/System/Library/Frameworks/CryptoKit.framework"
    _mod_sdk="$_sdk_fw_dir/Versions/A/Modules/CryptoKit.swiftmodule"

    echo "==> [build-cryptokit][$_arch] Staging into $_sysroot and $_sdk_stage"
    acquire_lock
    trap release_lock EXIT

    if [ -L "$_sdk_fw_dir" ]; then
        rm -f "$_sdk_fw_dir"
    fi

    mkdir -p "$_fw_dir/Versions/A/Resources" \
             "$_fw_dir/Versions/A/Modules/CryptoKit.swiftmodule" \
             "$_mod_sdk"

    cp -f "$_objdir/CryptoKit" "$_fw_dir/Versions/A/CryptoKit"
    cp -f "$CK_ROOT/Info.plist" "$_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$_objdir/CryptoKit.swiftmodule" "$_fw_dir/Versions/A/Modules/CryptoKit.swiftmodule/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/CryptoKit.swiftinterface" "$_fw_dir/Versions/A/Modules/CryptoKit.swiftmodule/${_slice_arch}-apple-macos.swiftinterface"
    cp -f "$_objdir/CryptoKit.swiftmodule" "$_mod_sdk/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/CryptoKit.swiftinterface" "$_mod_sdk/${_slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/Current/CryptoKit "$_fw_dir/CryptoKit"
    ln -sfn Versions/Current/Resources "$_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$_fw_dir/Modules"

    ln -sfn A "$_sdk_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Modules "$_sdk_fw_dir/Modules"

    release_lock
    trap - EXIT

    # 5. Audit all 40 iterm2 CryptoKit ABI symbols
    echo "==> [build-cryptokit][$_arch] Auditing 40 exported ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s9CryptoKit03ChaC4PolyO4open_5using10Foundation4DataVAC9SealedBoxV_AA12SymmetricKeyVtKFZ' \
        '_$s9CryptoKit03ChaC4PolyO4seal_5using5nonceAC9SealedBoxVx_AA12SymmetricKeyVAC5NonceVSgtK10Foundation12DataProtocolRzlFZ' \
        '_$s9CryptoKit03ChaC4PolyO5NonceVMa' \
        '_$s9CryptoKit03ChaC4PolyO5NonceVMn' \
        '_$s9CryptoKit0aB5ErrorO22incorrectParameterSizeyA2CmFWC' \
        '_$s9CryptoKit0aB5ErrorOMa' \
        '_$s9CryptoKit0aB5ErrorOs0C0AAMc' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV06publicF0AE06PublicF0Vvg' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV17rawRepresentationAGx_tKc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV9signature3for10Foundation4DataVx_tKAJ0J8ProtocolRzlF' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyVMa' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV16isValidSignature_3forSbx_q_t10Foundation12DataProtocolRzAjKR_r0_lF' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV17rawRepresentation10Foundation4DataVvg' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV17rawRepresentationAGx_tKc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyVMa' \
        '_$s9CryptoKit12HashFunctionP6update13bufferPointerySW_tFTj' \
        '_$s9CryptoKit12HashFunctionP8finalize6DigestQzyFTj' \
        '_$s9CryptoKit12HashFunctionPxycfCTj' \
        '_$s9CryptoKit12SHA256DigestV10Foundation15ContiguousBytesAAMc' \
        '_$s9CryptoKit12SHA256DigestVMa' \
        '_$s9CryptoKit12SHA256DigestVMn' \
        '_$s9CryptoKit12SHA256DigestVSTAAMc' \
        '_$s9CryptoKit12SymmetricKeyV15withUnsafeBytesyxxSWKXEKlF' \
        '_$s9CryptoKit12SymmetricKeyV4dataACx_tc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit12SymmetricKeyVMa' \
        '_$s9CryptoKit24HashedAuthenticationCodeVMn' \
        '_$s9CryptoKit24HashedAuthenticationCodeVyxG10Foundation15ContiguousBytesAAMc' \
        '_$s9CryptoKit24HashedAuthenticationCodeVyxGSTAAMc' \
        '_$s9CryptoKit3AESO3GCMO4open_5using14authenticating10Foundation4DataVAE9SealedBoxV_AA12SymmetricKeyVxtKAI0I8ProtocolRzlFZ' \
        '_$s9CryptoKit3AESO3GCMO4seal_5using5nonce14authenticatingAE9SealedBoxVx_AA12SymmetricKeyVAE5NonceVSgq_tK10Foundation12DataProtocolRzAqRR_r0_lFZ' \
        '_$s9CryptoKit3AESO3GCMO5NonceVMa' \
        '_$s9CryptoKit3AESO3GCMO5NonceVMn' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxV8combined10Foundation4DataVSgvg' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxV8combinedAG10Foundation4DataV_tcfC' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxVMa' \
        '_$s9CryptoKit4HKDFV9deriveKey05inputE8Material4info15outputByteCountAA09SymmetricE0VAI_qd__Sit10Foundation12DataProtocolRd__lFZ' \
        '_$s9CryptoKit4HMACV18authenticationCode3for5usingAA020HashedAuthenticationE0VyxGqd___AA12SymmetricKeyVt10Foundation12DataProtocolRd__lFZ' \
        '_$s9CryptoKit6SHA256VAA12HashFunctionAAMc' \
        '_$s9CryptoKit6SHA256VMa' \
        '_$s9CryptoKit6SHA256VMn'
    do
        if nm -gU "$_fw_dir/Versions/A/CryptoKit" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] CryptoKit.framework missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-CRYPTOKIT-PASS [$_arch] symbols=${_found}/40"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-CRYPTOKIT-ALL-PASS arches=arm64,amd64"
        ;;
esac
