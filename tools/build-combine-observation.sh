#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-combine-observation.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS P8-SUI-1:
#   - /usr/lib/swift/libswiftObservation.dylib (from Apple OSS Swift 6.2 Observation)
#   - /System/Library/Frameworks/Combine.framework/Versions/A/Combine (from OpenCombine MIT)
#   - /usr/lib/swift/libswiftDispatch.dylib (augmented with DispatchQueue: Combine.Scheduler ABI)
#
# Usage:
#   tools/build-combine-observation.sh [--arch arm64|amd64|both] [--module-only]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
MODULE_ONLY=0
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
        --module-only)
            MODULE_ONLY=1
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--module-only]"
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
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
SWIFT_TAG="swift-6.2-RELEASE"
SWIFT_COMMIT="1ff1cc1170617ab23ab74aa8b741c8daca1903f6"
SWIFT_URL="https://github.com/swiftlang/swift.git"
SWIFT_SRC="${EDEN_SWIFT_SRC:-}"
if [ -z "$SWIFT_SRC" ] || [ ! -d "$SWIFT_SRC/stdlib/public/Observation/Sources/Observation" ]; then
    SWIFT_SRC=""
    _cand="$BUILD/swift-src/swift"
    if [ -d "$_cand/stdlib/public/Observation/Sources/Observation" ]; then
        SWIFT_SRC="$_cand"
    fi
fi
if [ "$MODULE_ONLY" -eq 0 ] && { [ -z "$SWIFT_SRC" ] || [ ! -d "$SWIFT_SRC/stdlib/public/Observation/Sources/Observation" ]; }; then
    if [ "${EDEN_OFFLINE:-0}" = "1" ]; then
        echo "FAIL: missing upstream Swift Observation sources (set EDEN_SWIFT_SRC; EDEN_OFFLINE=1)" >&2
        exit 1
    fi
    command -v git >/dev/null 2>&1 || { echo "FAIL: git not found to clone Swift sources" >&2; exit 1; }
    mkdir -p "$BUILD/swift-src"
    echo "==> [build-combine-observation] Cloning $SWIFT_TAG into $BUILD/swift-src/swift"
    git clone --depth 1 --branch "$SWIFT_TAG" "$SWIFT_URL" "$BUILD/swift-src/swift" || exit 1
    SWIFT_SRC="$BUILD/swift-src/swift"
fi
if [ "$MODULE_ONLY" -eq 0 ] && [ -d "$SWIFT_SRC/stdlib/public/Observation/Sources/Observation" ]; then
    _swift_got=$(git -C "$SWIFT_SRC" rev-parse HEAD 2>/dev/null || true)
    if [ "$_swift_got" != "$SWIFT_COMMIT" ]; then
        echo "FAIL: [build-combine-observation] Swift source commit mismatch at $SWIFT_SRC: got '${_swift_got:-none}', expected $SWIFT_COMMIT ($SWIFT_TAG)" >&2
        exit 1
    fi
fi
[ -n "$SWIFT_SRC" ] || SWIFT_SRC="$BUILD/swift-src/swift"
SWIFT_BUILD="$BUILD/swift-src/build-core"
OBS_SRC="$SWIFT_SRC/stdlib/public/Observation/Sources/Observation"
OBS_GLUE="$ROOT/Libraries/SwiftOverlays/Observation"
DISPATCH_OVERLAY="$ROOT/Libraries/SwiftOverlays/Dispatch"
COMBINE_ROOT="$ROOT/Frameworks/Combine"
OC_SRC="$COMBINE_ROOT/OpenCombine/Sources"
SHIM_SRC="$COMBINE_ROOT/EdenCombineShims"

if [ "$MODULE_ONLY" -eq 0 ]; then
    [ -d "$OBS_SRC" ] || { echo "FAIL: missing Apple OSS Observation sources at $OBS_SRC" >&2; exit 1; }
fi
[ -d "$OC_SRC/OpenCombine" ] || { echo "FAIL: missing vendored OpenCombine sources at $OC_SRC" >&2; exit 1; }

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 120 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

rewrite_swift_deps() {
    local dylib="$1"
    for dep in \
        libswiftCore.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftCoreGraphics.dylib \
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
        libswiftObservation.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib
    do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$dylib" 2>/dev/null || true
    done
    codesign -f -s - "$dylib" 2>/dev/null || true
}

verify_dylib() {
    local dylib="$1"
    local expected_arch="$2"
    local expected_id="$3"

    local got_arch got_id
    got_arch=$(lipo -archs "$dylib")
    [ "$got_arch" = "$expected_arch" ] || { echo "FAIL: $dylib arch=$got_arch != $expected_arch" >&2; exit 1; }
    got_id=$(otool -D "$dylib" | tail -n +2 | head -n 1)
    [ "$got_id" = "$expected_id" ] || { echo "FAIL: $dylib id=$got_id != $expected_id" >&2; exit 1; }
    if otool -L "$dylib" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode"; then
        echo "FAIL: $dylib has forbidden linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir sdk_stage core_build cc_extra swift_extra

    sysroot="$BUILD/sysroot-$arch"
    objdir="$BUILD/obj-combine-observation-$arch"
    sdk_stage="$BUILD/sdk-edenos-$arch"
    core_build="$SWIFT_BUILD-$arch"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos14.0"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos14.0"
        cc_extra="-mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    [ -f "$swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$swift_sys/libswift_Concurrency.dylib" ] || { echo "FAIL: missing $swift_sys/libswift_Concurrency.dylib" >&2; exit 1; }
    if [ "$MODULE_ONLY" -eq 0 ]; then
        [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw" >&2; exit 1; }
        [ -f "$swift_sys/libswiftFoundation.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftFoundation.dylib" >&2; exit 1; }
    fi

    rm -rf "$objdir"
    mkdir -p "$objdir"
    local oc_core_files
    oc_core_files=$(find "$OC_SRC/OpenCombine" -name '*.swift' | sort)
    if [ "$MODULE_ONLY" -eq 1 ]; then
        echo "==> [build-combine-observation][$arch] Building Combine Swift module only ($target)"
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
            -swift-version 5 \
            -module-name Combine \
            -module-alias OpenCombine=Combine \
            -target "$target" -sdk "$SDK" $swift_extra \
            -I "$OC_SRC/COpenCombineHelpers/include" \
            -emit-module -emit-module-path "$objdir/Combine.swiftmodule" \
            -emit-module-interface-path "$objdir/Combine.swiftinterface" \
            -c $oc_core_files "$SHIM_SRC/Publishers.CombineLatest.swift" "$SHIM_SRC/Publishers.Merge.swift" \
            -o "$objdir/CombineCore.o"

        local combine_fw_dir="$sysroot/System/Library/Frameworks/Combine.framework"
        local combine_mod_sys="$combine_fw_dir/Versions/A/Modules/Combine.swiftmodule"
        local combine_mod_sdk="$sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules/Combine.swiftmodule"
        mkdir -p "$combine_mod_sys" "$combine_mod_sdk" "$combine_fw_dir/Versions/A/Resources"
        cp -f "$objdir/Combine.swiftmodule" "$combine_mod_sys/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/Combine.swiftinterface" "$combine_mod_sys/${slice_arch}-apple-macos.swiftinterface"
        cp -f "$objdir/Combine.swiftmodule" "$combine_mod_sdk/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/Combine.swiftinterface" "$combine_mod_sdk/${slice_arch}-apple-macos.swiftinterface"
        cp -f "$COMBINE_ROOT/Info.plist" "$combine_fw_dir/Versions/A/Resources/Info.plist"
        ln -sfn A "$combine_fw_dir/Versions/Current"
        ln -sfn Versions/Current/Resources "$combine_fw_dir/Resources"
        ln -sfn Versions/Current/Modules "$combine_fw_dir/Modules"
        echo "BUILD-COMBINE-MODULE-PASS [$arch]"
        return 0
    fi
    [ -d "$core_build/include" ] || { echo "FAIL: [$arch] missing $core_build/include (run tools/build-swift-core.sh first)" >&2; exit 1; }
    echo "==> [build-combine-observation][$arch] Building Observation + Combine ($target)"

    # ------------------------------------------------------------------
    # 1. libswiftObservation.dylib (Apple OSS Swift 6.2 Observation)
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$OBS_GLUE/observation_force_load.c" -o "$objdir/observation_force_load.o"

    clang++ -std=c++17 -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $cc_extra \
        -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS \
        -DSWIFT_TARGET_OS_DARWIN=1 -DSWIFT_THREADING_DARWIN=1 \
        -I"$SWIFT_SRC/stdlib/public/SwiftShims" \
        -I"$SWIFT_SRC/stdlib/include" \
        -I"$SWIFT_SRC/include" \
        -I"$core_build/include" \
        -c "$OBS_SRC/Locking.cpp" -o "$objdir/Locking.o"

    clang++ -std=c++17 -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $cc_extra \
        -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS \
        -DSWIFT_TARGET_OS_DARWIN=1 -DSWIFT_THREADING_DARWIN=1 \
        -I"$SWIFT_SRC/stdlib/public/SwiftShims" \
        -I"$SWIFT_SRC/stdlib/include" \
        -I"$SWIFT_SRC/include" \
        -I"$core_build/include" \
        -c "$OBS_SRC/ThreadLocal.cpp" -o "$objdir/ThreadLocal.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -module-name Observation \
        -target "$target" -sdk "$SDK" $swift_extra \
        -Xfrontend -disable-implicit-string-processing-module-import \
        -Xfrontend -define-availability -Xfrontend "SwiftStdlib 5.1:macOS 10.15, iOS 13.0, tvOS 13.0, watchOS 6.0" \
        -Xfrontend -define-availability -Xfrontend "SwiftStdlib 5.9:macOS 14.0, iOS 17.0, tvOS 17.0, watchOS 10.0" \
        -Xfrontend -define-availability -Xfrontend "SwiftStdlib 6.0:macOS 15.0, iOS 18.0, tvOS 18.0, watchOS 11.0" \
        -Xfrontend -define-availability -Xfrontend "SwiftStdlib 6.2:macOS 26.0, iOS 26.0, tvOS 26.0, watchOS 26.0" \
        -enable-experimental-feature Macros \
        -enable-experimental-feature ExtensionMacros \
        -emit-module -emit-module-path "$objdir/Observation.swiftmodule" \
        -emit-module-interface-path "$objdir/Observation.swiftinterface" \
        -c "$OBS_SRC/Locking.swift" \
           "$OBS_SRC/Observable.swift" \
           "$OBS_SRC/ObservationRegistrar.swift" \
           "$OBS_SRC/ObservationTracking.swift" \
           "$OBS_SRC/Observations.swift" \
           "$OBS_SRC/ThreadLocal.swift" \
        -o "$objdir/Observation.o"

    clang++ -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftObservation.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/Observation.o" \
        "$objdir/Locking.o" \
        "$objdir/ThreadLocal.o" \
        "$objdir/observation_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswift_Concurrency.dylib" \
        -lSystem \
        -o "$objdir/libswiftObservation.dylib"
    rewrite_swift_deps "$objdir/libswiftObservation.dylib"
    verify_dylib "$objdir/libswiftObservation.dylib" "$slice_arch" "/usr/lib/swift/libswiftObservation.dylib"

    # ------------------------------------------------------------------
    # 2. Combine.framework (OpenCombine MIT + Dispatch + Foundation + Helpers)
    # ------------------------------------------------------------------
    clang++ -std=c++17 -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$OC_SRC/COpenCombineHelpers/include" \
        -c "$OC_SRC/COpenCombineHelpers/COpenCombineHelpers.cpp" \
        -o "$objdir/COpenCombineHelpers.o"

    local oc_fdn_files
    oc_fdn_files=$(find "$OC_SRC/OpenCombineFoundation" -name '*.swift' ! -name 'URLSession.swift' | sort)

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name Combine \
        -module-alias OpenCombine=Combine \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$OC_SRC/COpenCombineHelpers/include" \
        -emit-module -emit-module-path "$objdir/Combine.swiftmodule" \
        -emit-module-interface-path "$objdir/Combine.swiftinterface" \
        -c $oc_core_files "$SHIM_SRC/Publishers.CombineLatest.swift" "$SHIM_SRC/Publishers.Merge.swift" \
        -o "$objdir/CombineCore.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name OpenCombineDispatch \
        -module-alias OpenCombine=Combine \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$objdir" -I "$OC_SRC/COpenCombineHelpers/include" \
        -c "$OC_SRC/OpenCombineDispatch/DispatchQueue+Scheduler.swift" \
        -o "$objdir/OpenCombineDispatch.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name OpenCombineFoundation \
        -module-alias OpenCombine=Combine \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$objdir" -I "$OC_SRC/COpenCombineHelpers/include" \
        -c $oc_fdn_files \
        -o "$objdir/OpenCombineFoundation.o"

    clang++ -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/Combine.framework/Versions/A/Combine \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/CombineCore.o" \
        "$objdir/OpenCombineDispatch.o" \
        "$objdir/OpenCombineFoundation.o" \
        "$objdir/COpenCombineHelpers.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswift_Concurrency.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$swift_sys/libswiftDispatch.dylib" \
        "$swift_sys/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/Combine"
    rewrite_swift_deps "$objdir/Combine"
    verify_dylib "$objdir/Combine" "$slice_arch" "/System/Library/Frameworks/Combine.framework/Versions/A/Combine"

    # ------------------------------------------------------------------
    # 3. Augment libswiftDispatch.dylib with canonical DispatchQueue: Combine.Scheduler ABI
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$DISPATCH_OVERLAY/dispatch_shims.c" -o "$objdir/dispatch_shims.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name Dispatch -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$objdir" -I "$OC_SRC/COpenCombineHelpers/include" \
        -c "$DISPATCH_OVERLAY/Dispatch.swift" \
           "$DISPATCH_OVERLAY/DispatchCombineScheduler.swift" \
        -o "$objdir/DispatchWithCombine.o"

    clang -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftDispatch.dylib \
        -current_version 56.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/DispatchWithCombine.o" \
        "$objdir/dispatch_shims.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$objdir/Combine" \
        -lobjc -lSystem \
        -o "$objdir/libswiftDispatch.dylib"
    rewrite_swift_deps "$objdir/libswiftDispatch.dylib"
    verify_dylib "$objdir/libswiftDispatch.dylib" "$slice_arch" "/usr/lib/swift/libswiftDispatch.dylib"

    # ------------------------------------------------------------------
    # 4. Stage into sysroot-{arm64,amd64} and sdk-edenos-{arm64,amd64}
    # ------------------------------------------------------------------
    local combine_fw_dir="$sysroot/System/Library/Frameworks/Combine.framework"
    local obs_mod_sys="$swift_sys/Observation.swiftmodule"
    local obs_mod_sdk="$sdk_stage/usr/lib/swift/Observation.swiftmodule"
    local comb_mod_sdk="$sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules/Combine.swiftmodule"

    echo "==> [build-combine-observation][$arch] Staging into $sysroot and $sdk_stage"
    if [ "$arch" = "arm64" ]; then
        acquire_lock
        trap release_lock EXIT
    fi

    # Observation dylib + swiftmodule/swiftinterface
    cp -f "$objdir/libswiftObservation.dylib" "$swift_sys/libswiftObservation.dylib"
    mkdir -p "$obs_mod_sys" "$obs_mod_sdk"
    cp -f "$objdir/Observation.swiftmodule" "$obs_mod_sys/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/Observation.swiftinterface" "$obs_mod_sys/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/Observation.swiftmodule" "$obs_mod_sdk/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/Observation.swiftinterface" "$obs_mod_sdk/${slice_arch}-apple-macos.swiftinterface"

    # Combine.framework bundle + swiftmodule/swiftinterface
    mkdir -p "$combine_fw_dir/Versions/A/Resources" \
             "$combine_fw_dir/Versions/A/Modules/Combine.swiftmodule" \
             "$comb_mod_sdk"
    cp -f "$objdir/Combine" "$combine_fw_dir/Versions/A/Combine"
    cp -f "$COMBINE_ROOT/Info.plist" "$combine_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$objdir/Combine.swiftmodule" "$combine_fw_dir/Versions/A/Modules/Combine.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/Combine.swiftinterface" "$combine_fw_dir/Versions/A/Modules/Combine.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/Combine.swiftmodule" "$comb_mod_sdk/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/Combine.swiftinterface" "$comb_mod_sdk/${slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$combine_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Combine "$combine_fw_dir/Combine"
    ln -sfn Versions/Current/Resources "$combine_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$combine_fw_dir/Modules"

    # Updated libswiftDispatch.dylib with DispatchQueue: Combine.Scheduler ABI
    cp -f "$objdir/libswiftDispatch.dylib" "$swift_sys/libswiftDispatch.dylib"

    if [ "$arch" = "arm64" ]; then
        release_lock
        trap - EXIT
    fi

    # Relink Foundation.framework now that the real Combine.framework replaces
    # the temporary link stub used for the first Foundation pass.
    echo "==> [build-combine-observation][$arch] Relinking Foundation with Combine.framework present"
    EDEN_BUILD_DIR="$BUILD" \
    BUILD_ROOT="$BUILD" \
    EDEN_SYSROOT="$sysroot" \
    EDEN_BUILDLOCK="$LOCK" \
    SDK="$SDK" \
        sh "$ROOT/tools/build-swift-foundation-overlay.sh" --arch "$arch" --relink-only

    # ------------------------------------------------------------------
    # 5. Symbol Parity & Binary Hygiene Audit (8 Observation + 24 Combine + Dispatch Scheduler)
    # ------------------------------------------------------------------
    echo "==> [build-combine-observation][$arch] Auditing exported ABI symbols"
    local missing=0
    local obs_found=0
    local comb_found=0

    for sym in \
        '_$s11Observation0A9RegistrarV12withMutation2of7keyPath_q0_x_s03KeyG0Cyxq_Gq0_yKXEtKAA10ObservableRzr1_lF' \
        '_$s11Observation0A9RegistrarV6access_7keyPathyx_s03KeyE0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarV6didSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarV7willSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarVACycfC' \
        '_$s11Observation0A9RegistrarVMa' \
        '_$s11Observation0A9RegistrarVMn' \
        '_$s11Observation10ObservableMp'
    do
        if nm -gU "$swift_sys/libswiftObservation.dylib" | grep -qF " $sym"; then
            obs_found=$((obs_found + 1))
        else
            echo "FAIL: [$arch] libswiftObservation.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s25ObjectWillChangePublisher7Combine010ObservableA0PTl' \
        '_$s7Combine10PublishersO11AutoconnectC8upstreamxvg' \
        '_$s7Combine10PublishersO11AutoconnectCMn' \
        '_$s7Combine11CancellableP6cancelyyFTj' \
        '_$s7Combine14AnyCancellableC5store2inyShyACGz_tF' \
        '_$s7Combine14AnyCancellableCMn' \
        '_$s7Combine16ObservableObjectMp' \
        '_$s7Combine16ObservableObjectP0C19WillChangePublisherAC_AA0F0Tn' \
        '_$s7Combine16ObservableObjectP16objectWillChange0ceF9PublisherQzvgTq' \
        '_$s7Combine16ObservableObjectPA2A0bC9PublisherC0c10WillChangeD0RtzrlE06objecteF0AEvg' \
        '_$s7Combine18PassthroughSubjectCMn' \
        '_$s7Combine20ConnectablePublisherPAAE11autoconnectAA10PublishersO11AutoconnectCy_xGyF' \
        '_$s7Combine25ObservableObjectPublisherC4sendyyF' \
        '_$s7Combine25ObservableObjectPublisherCAA0D0AAWP' \
        '_$s7Combine25ObservableObjectPublisherCMa' \
        '_$s7Combine25ObservableObjectPublisherCMn' \
        '_$s7Combine9PublishedV12initialValueACyxGx_tcfC' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluiMZ' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluigZ' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluisZ' \
        '_$s7Combine9PublishedV9PublisherVMn' \
        '_$s7Combine9PublishedVMa' \
        '_$s7Combine9PublishedVMn' \
        '_$s7Combine9PublisherPAAs5NeverO7FailureRtzrlE4sink12receiveValueAA14AnyCancellableCy6OutputQzc_tF'
    do
        if nm -gU "$combine_fw_dir/Versions/A/Combine" | grep -qF " $sym"; then
            comb_found=$((comb_found + 1))
        else
            echo "FAIL: [$arch] Combine.framework missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$sSo17OS_dispatch_queueC7Combine9Scheduler8DispatchMc' \
        '_$sSo17OS_dispatch_queueC8DispatchE16SchedulerOptionsVMn' \
        '_$sSo17OS_dispatch_queueC8DispatchE17SchedulerTimeTypeVMn' \
        '_$sSo17OS_dispatch_queueC8DispatchE17SchedulerTimeTypeV6StrideV12millisecondsyAGSiFZ'
    do
        if ! nm -gU "$swift_sys/libswiftDispatch.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftDispatch.dylib missing $sym" >&2
            missing=1
        fi
    done

    [ "$missing" -eq 0 ] || exit 1
    echo "BUILD-COMBINE-OBSERVATION-PASS [$arch] observation=${obs_found}/8 combine=${comb_found}/24"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-COMBINE-OBSERVATION-ALL-PASS arches=arm64,amd64"
        ;;
esac
