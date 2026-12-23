#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swift-string-processing.sh: Reproducible dual-arch (arm64 + amd64)
# builder/stager for EdenOS libswift_StringProcessing.dylib
# (APP-COTEDITOR-STRINGPROCESSING-1).
#
# Usage:
#   sh tools/build-swift-string-processing.sh [--arch arm64|amd64|x86_64|both]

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
SRC_DIR="$ROOT/Libraries/SwiftOverlays/_StringProcessing"

[ -f "$SRC_DIR/StringProcessingOverlay.swift" ] || { echo "FAIL: missing $SRC_DIR/StringProcessingOverlay.swift" >&2; exit 1; }
[ -f "$SRC_DIR/StringProcessingC.c" ] || { echo "FAIL: missing $SRC_DIR/StringProcessingC.c" >&2; exit 1; }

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
    _objdir="$BUILD/obj-swift-stringprocessing-$_arch"

    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _target="arm64-apple-macos14.0"
        _c_extra=""
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _c_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _swift_sys="$_sysroot/usr/lib/swift"
    _icu_dylib="$_sysroot/usr/lib/libicucore.A.dylib"
    _icu_inc="$_sysroot/usr/include"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$_icu_dylib" ] || { echo "FAIL: missing $_icu_dylib" >&2; exit 1; }
    [ -f "$_icu_inc/unicode/uregex.h" ] || { echo "FAIL: missing $_icu_inc/unicode/uregex.h" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-swift-string-processing][$_arch] Building libswift_StringProcessing.dylib ($_target)"

    # 1. Compile ICU uregex C bridge
    # shellcheck disable=SC2086
    clang -arch "$_slice_arch" -O2 -Wall -Wextra \
        -mmacosx-version-min=14.0 -isysroot "$SDK" \
        -I"$_icu_inc" $_c_extra \
        -c "$SRC_DIR/StringProcessingC.c" \
        -o "$_objdir/StringProcessingC.o"

    # 2. Compile Swift _StringProcessing module with library evolution enabled
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name _StringProcessing \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -emit-module -emit-module-path "$_objdir/_StringProcessing.swiftmodule" \
        -emit-module-interface-path "$_objdir/_StringProcessing.swiftinterface" \
        -c "$SRC_DIR/StringProcessingOverlay.swift" \
        -o "$_objdir/StringProcessingOverlay.o"

    # 3. Link libswift_StringProcessing.dylib against EdenOS Swift stdlib + ICU
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswift_StringProcessing.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/StringProcessingOverlay.o" \
        "$_objdir/StringProcessingC.o" \
        "$_swift_sys/libswiftCore.dylib" \
        "$_icu_dylib" \
        -lSystem \
        -o "$_objdir/libswift_StringProcessing.dylib"

    rewrite_deps "$_objdir/libswift_StringProcessing.dylib"
    verify_dylib "$_objdir/libswift_StringProcessing.dylib" "$_slice_arch" "/usr/lib/swift/libswift_StringProcessing.dylib"

    # 4. Stage into sysroot
    _mod_sys="$_swift_sys/_StringProcessing.swiftmodule"
    echo "==> [build-swift-string-processing][$_arch] Staging into $_swift_sys"
    acquire_lock
    trap release_lock EXIT

    mkdir -p "$_swift_sys" "$_mod_sys"
    cp -f "$_objdir/libswift_StringProcessing.dylib" "$_swift_sys/libswift_StringProcessing.dylib"
    cp -f "$_objdir/_StringProcessing.swiftmodule" "$_mod_sys/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/_StringProcessing.swiftinterface" "$_mod_sys/${_slice_arch}-apple-macos.swiftinterface"

    release_lock
    trap - EXIT

    # 5. Audit all 18 coteditor _StringProcessing ABI symbols + core baseline symbols
    echo "==> [build-swift-string-processing][$_arch] Auditing 18 coteditor ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s17_StringProcessing18RegexSemanticLevelV13unicodeScalarACvgZ' \
        '_$s17_StringProcessing18RegexSemanticLevelVMa' \
        '_$s17_StringProcessing5RegexV06_regexA07versionACyxGSS_SitcfC' \
        '_$s17_StringProcessing5RegexV11ignoresCaseyACyxGSbF' \
        '_$s17_StringProcessing5RegexV17matchingSemanticsyACyxGAA0C13SemanticLevelVF' \
        '_$s17_StringProcessing5RegexV18dotMatchesNewlinesyACyxGSbF' \
        '_$s17_StringProcessing5RegexV23anchorsMatchLineEndingsyACyxGSbF' \
        '_$s17_StringProcessing5RegexV5MatchV13dynamicMemberqd__s7KeyPathCyxqd__G_tcluig' \
        '_$s17_StringProcessing5RegexV5MatchV13dynamicMemberqd__s7KeyPathCyxqd__G_tcluipMV' \
        '_$s17_StringProcessing5RegexV_2asACyxGSS_xmtKcfC' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE10firstRange2ofSnySS5IndexVGSgqd___tAA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE14trimmingPrefixySsqd__AA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE6starts4withSbqd___tAA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE8containsySbqd___tAA14RegexComponentRd__lF' \
        '_$sSl17_StringProcessingSQ7ElementRpzrlE5split9separator9maxSplits25omittingEmptySubsequencesSay11SubSequenceQzGqd___SiSbtSlRd__ABQyd__ACRSlF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE7replace_4with15maxReplacementsyqd_0__qd__SitSlRd__AA14RegexComponentRd_0_SJ7ElementRtd__r0_lF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE9replacing_15maxReplacements4withxqd_1__Siqd_0_AA5RegexV5MatchVyqd___GKXEtK0I6OutputQyd_1_Rsd__SlRd_0_AA0I9ComponentRd_1_SJ7ElementRtd_0_r1_lF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE9replacing_4with15maxReplacementsxqd_0__qd__SitSlRd__AA14RegexComponentRd_0_SJ7ElementRtd__r0_lF'
    do
        if nm -gU "$_swift_sys/libswift_StringProcessing.dylib" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] libswift_StringProcessing.dylib missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-SWIFT-STRINGPROCESSING-PASS [$_arch] symbols=${_found}/18"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SWIFT-STRINGPROCESSING-ALL-PASS arches=arm64,amd64"
        ;;
esac
