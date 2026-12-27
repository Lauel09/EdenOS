#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-APPKIT-2-abi-encodings-gate.sh -- APP-SHARED-APPKIT-1 host + arm64 HVF
# permanent gate for all 40 ported AppKit per-class ABI type-encoding oracles
# (slices 10a-10j), plus the macOS-SDK-built NSShadow/NSTextTab readback test
#
# Builds Frameworks/AppKit from the working tree with the toolchain compiler into a
# private sysroot/SDK copy, boots an image made from that copy, and checks in the
# guest that the image's AppKit is the binary that was built.  The shared sysroot is
# never modified.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "APPKIT-2-abi-encodings" "$@"

ROOT="$GATE_ROOT"
BUILD="${EDEN_BUILD:-$GATE_BUILD}"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
mkdir -p "$OUT_BASE"
WORK_DIR=$(mktemp -d "${OUT_BASE:?}/private.XXXXXX")

run_host_tests() {
    _cc=$(command -v clang)
    echo "=== [host] AppKit all 10a-10j ABI type-encoding oracles ==="
    _host_run=0
    for _spec in \
        "appkit_nsaccessibilitycustomaction_test:13" \
        "appkit_nsaccessibilityelement_test:33" \
        "appkit_nsaffinetransform_test:19" \
        "appkit_nsanimationcontext_test:41" \
        "appkit_nsbezierpath_test:24" \
        "appkit_nscollectionlayoutanchor_test:14" \
        "appkit_nscollectionlayoutboundarysupplementaryitem_test:26" \
        "appkit_nscollectionlayoutdecorationitem_test:19" \
        "appkit_nscollectionlayoutdimension_test:12" \
        "appkit_nscollectionlayoutedgespacing_test:10" \
        "appkit_nscollectionlayoutgroup_test:16" \
        "appkit_nscollectionlayoutitem_test:22" \
        "appkit_nscollectionlayoutsection_test:25" \
        "appkit_nscollectionlayoutsize_test:9" \
        "appkit_nscollectionlayoutspacing_test:9" \
        "appkit_nscollectionlayoutsupplementaryitem_test:23" \
        "appkit_nscollectionviewcompositionallayoutconfiguration_test:13" \
        "appkit_nscollectionviewlayoutattributes_test:32" \
        "appkit_nscolorlist_test:21" \
        "appkit_nscolorspace_test:18" \
        "appkit_nscursor_test:27" \
        "appkit_nsdraggingimagecomponent_test:14" \
        "appkit_nsdraggingitem_test:23" \
        "appkit_nsglyphinfo_test:25" \
        "appkit_nsgradient_test:23" \
        "appkit_nshelpmanager_test:42" \
        "appkit_nsimagesymbolconfiguration_test:26" \
        "appkit_nspasteboarditem_test:24" \
        "appkit_nsscrubberlayoutattributes_test:21" \
        "appkit_nsshadow_test:21" \
        "appkit_nssound_test:37" \
        "appkit_nsstoryboardsegue_test:24" \
        "appkit_nstextblock_test:110" \
        "appkit_nstextlist_test:85" \
        "appkit_nstexttab_test:26" \
        "appkit_nstexttable_test:45" \
        "appkit_nstexttableblock_test:44" \
        "appkit_nstoolbaritem_test:133" \
        "appkit_nstrackingarea_test:23" \
        "appkit_nsworkspaceopenconfiguration_test:23"; do
        _name=${_spec%%:*}
        _want=${_spec##*:}
        "$_cc" -fobjc-arc -Wall -Wextra -framework Foundation -framework AppKit \
            "$ROOT/tools/tests/apitests/appkit/$_name.m" -o "$OUT_BASE/$_name-host" \
            > "$OUT_BASE/$_name-build.log" 2>&1 || {
            cat "$OUT_BASE/$_name-build.log" >&2
            return 1
        }
        "$OUT_BASE/$_name-host" > "$OUT_BASE/$_name-host.log" 2>&1
        _rc=$?
        _checks=$(grep -c "^CHECK " "$OUT_BASE/$_name-host.log" || true)
        echo "HOST $_name rc=$_rc checks=$_checks"
        if [ "$_rc" -ne 0 ]; then
            grep "^TYPE_ENCODING\\|^CHECK .*: FAIL$\\|^SUMMARY " "$OUT_BASE/$_name-host.log" >&2 || true
            return 1
        fi
        [ "$_checks" -eq "$_want" ] || {
            echo "FAIL: $_name expected $_want checks, got $_checks" >&2
            return 1
        }
        grep -q "^SUMMARY $_name fails=0$" "$OUT_BASE/$_name-host.log" || {
            echo "FAIL: $_name summary mismatch" >&2
            return 1
        }
        _host_run=$((_host_run + 1))
    done
    echo "APPKIT-2-ABI-ENCODINGS-HOST tests_run=$_host_run expected=40"
    [ "$_host_run" -eq 40 ] || {
        echo "FAIL: host ran $_host_run tests, expected 40" >&2
        return 1
    }
    echo "CHECK host-appkit-2-abi-encodings: PASS"
    echo "=== [host] macOS SDK NSShadow/NSTextTab readback ==="
    _host_sdk=$(xcrun --show-sdk-path)
    _host_arch=$(uname -m)
    "$_cc" -arch "$_host_arch" -isysroot "$_host_sdk" -mmacosx-version-min=11.0 \
        -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsshadow_nstexttab_sdk_test.m" \
        -framework AppKit -framework Foundation \
        -o "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host" \
        > "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-build.log" 2>&1 || {
        cat "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-build.log" >&2
        return 1
    }
    "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host" \
        > "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host.log" 2>&1
    _sdk_rc=$?
    _sdk_checks=$(grep -c "^CHECK " "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host.log" || true)
    echo "HOST appkit_nsshadow_nstexttab_sdk_test rc=$_sdk_rc checks=$_sdk_checks"
    if [ "$_sdk_rc" -ne 0 ]; then
        grep "^CHECK .*: FAIL$\|^SUMMARY " "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host.log" >&2 || true
        return 1
    fi
    [ "$_sdk_checks" -eq 20 ] || {
        echo "FAIL: appkit_nsshadow_nstexttab_sdk_test expected 20 checks, got $_sdk_checks" >&2
        return 1
    }
    grep -q "^SUMMARY appkit_nsshadow_nstexttab_sdk_test fails=0$" \
        "$OUT_BASE/appkit_nsshadow_nstexttab_sdk_test-host.log" || {
        echo "FAIL: appkit_nsshadow_nstexttab_sdk_test summary mismatch" >&2
        return 1
    }

    echo "=== [host] macOS SDK ABI parity test (scroll/paragraph/table/print/bitmap) ==="
    "$_cc" -arch "$_host_arch" -isysroot "$_host_sdk" -mmacosx-version-min=11.0 \
        -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        "$ROOT/tools/tests/apitests/appkit/appkit_abi_sdk_parity_test.m" \
        -framework AppKit -framework Foundation \
        -o "$OUT_BASE/appkit_abi_sdk_parity_test-host" \
        > "$OUT_BASE/appkit_abi_sdk_parity_test-build.log" 2>&1 || {
        cat "$OUT_BASE/appkit_abi_sdk_parity_test-build.log" >&2
        return 1
    }
    "$OUT_BASE/appkit_abi_sdk_parity_test-host" \
        > "$OUT_BASE/appkit_abi_sdk_parity_test-host.log" 2>&1
    _parity_rc=$?
    _parity_checks=$(grep -c "^CHECK " "$OUT_BASE/appkit_abi_sdk_parity_test-host.log" || true)
    echo "HOST appkit_abi_sdk_parity_test rc=$_parity_rc checks=$_parity_checks"
    if [ "$_parity_rc" -ne 0 ] || [ "$_parity_checks" -ne 36 ] ||
        ! grep -q "^SUMMARY appkit_abi_sdk_parity_test fails=0$" \
            "$OUT_BASE/appkit_abi_sdk_parity_test-host.log"; then
        cat "$OUT_BASE/appkit_abi_sdk_parity_test-host.log" >&2
        return 1
    fi
    grep "^VAL " "$OUT_BASE/appkit_abi_sdk_parity_test-host.log" > "$OUT_BASE/appkit_abi_sdk_parity_test-host.vals"
    echo "CHECK host-appkit-abi-sdk-parity: PASS"

    echo "=== [host] NSTextAlignment archive and drawing oracles ==="
    _align_fixtures="$OUT_BASE/align-fixtures"
    rm -rf "$_align_fixtures"
    if ! "$_cc" -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        -framework Foundation -framework AppKit \
        "$ROOT/tools/tests/apitests/appkit/appkit_nstextalignment_archive_test.m" \
        -o "$OUT_BASE/appkit_nstextalignment_archive_test-host" \
        > "$OUT_BASE/appkit_nstextalignment_archive_test-build.log" 2>&1; then
        cat "$OUT_BASE/appkit_nstextalignment_archive_test-build.log" >&2
        return 1
    fi
    if ! "$OUT_BASE/appkit_nstextalignment_archive_test-host" --write-fixtures "$_align_fixtures" \
        > "$OUT_BASE/appkit_nstextalignment_archive_test-write.log" 2>&1; then
        cat "$OUT_BASE/appkit_nstextalignment_archive_test-write.log" >&2
        return 1
    fi
    "$OUT_BASE/appkit_nstextalignment_archive_test-host" "$_align_fixtures" \
        > "$OUT_BASE/appkit_nstextalignment_archive_test-host.log" 2>&1
    _align_rc=$?
    _align_checks=$(grep -c "^CHECK " "$OUT_BASE/appkit_nstextalignment_archive_test-host.log" || true)
    echo "HOST appkit_nstextalignment_archive_test rc=$_align_rc checks=$_align_checks"
    if [ "$_align_rc" -ne 0 ] || [ "$_align_checks" -ne 10 ] ||
        ! grep -q "^SUMMARY appkit_nstextalignment_archive_test fails=0$" \
            "$OUT_BASE/appkit_nstextalignment_archive_test-host.log"; then
        cat "$OUT_BASE/appkit_nstextalignment_archive_test-host.log" >&2
        return 1
    fi
    if ! "$_cc" -fobjc-arc -Wall -Wextra \
        -framework Foundation -framework AppKit \
        "$ROOT/tools/tests/apitests/appkit/appkit_nstextalignment_draw_test.m" \
        -o "$OUT_BASE/appkit_nstextalignment_draw_test-host" \
        > "$OUT_BASE/appkit_nstextalignment_draw_test-build.log" 2>&1; then
        cat "$OUT_BASE/appkit_nstextalignment_draw_test-build.log" >&2
        return 1
    fi
    "$OUT_BASE/appkit_nstextalignment_draw_test-host" \
        > "$OUT_BASE/appkit_nstextalignment_draw_test-host.log" 2>&1
    _draw_rc=$?
    _draw_checks=$(grep -c "^CHECK " "$OUT_BASE/appkit_nstextalignment_draw_test-host.log" || true)
    echo "HOST appkit_nstextalignment_draw_test rc=$_draw_rc checks=$_draw_checks"
    if [ "$_draw_rc" -ne 0 ] || [ "$_draw_checks" -ne 4 ] ||
        ! grep -q "^SUMMARY appkit_nstextalignment_draw_test fails=0$" \
            "$OUT_BASE/appkit_nstextalignment_draw_test-host.log"; then
        cat "$OUT_BASE/appkit_nstextalignment_draw_test-host.log" >&2
        return 1
    fi

    echo "=== [host] Scoreboard-used missing AppKit selectors ==="
    if ! "$_cc" -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        -framework Foundation -framework AppKit \
        "$ROOT/tools/tests/apitests/appkit/appkit_scoreboard_missing_methods_test.m" \
        -o "$OUT_BASE/appkit_scoreboard_missing_methods_test-host" \
        > "$OUT_BASE/appkit_scoreboard_missing_methods_test-build.log" 2>&1; then
        cat "$OUT_BASE/appkit_scoreboard_missing_methods_test-build.log" >&2
        return 1
    fi
    "$OUT_BASE/appkit_scoreboard_missing_methods_test-host" \
        > "$OUT_BASE/appkit_scoreboard_missing_methods_test-host.log" 2>&1
    _score_rc=$?
    _score_checks=$(grep -c "^CHECK " "$OUT_BASE/appkit_scoreboard_missing_methods_test-host.log" || true)
    echo "HOST appkit_scoreboard_missing_methods_test rc=$_score_rc checks=$_score_checks"
    if [ "$_score_rc" -ne 0 ] || [ "$_score_checks" -ne 74 ] ||
        ! grep -q "^SUMMARY appkit_scoreboard_missing_methods_test fails=0$" \
            "$OUT_BASE/appkit_scoreboard_missing_methods_test-host.log"; then
        cat "$OUT_BASE/appkit_scoreboard_missing_methods_test-host.log" >&2
        return 1
    fi

    echo "=== [host] Text block and text table layout and drawing oracles ==="
    for _spec in \
        "appkit_nstextblock_layout_test:42" \
        "appkit_nstexttable_layout_test:56"; do
        _name=${_spec%%:*}
        _want=${_spec##*:}
        if ! "$_cc" -fno-objc-arc -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
            -framework Foundation -framework AppKit -framework CoreGraphics \
            "$ROOT/tools/tests/apitests/appkit/$_name.m" \
            -o "$OUT_BASE/$_name-host" \
            > "$OUT_BASE/$_name-build.log" 2>&1; then
            cat "$OUT_BASE/$_name-build.log" >&2
            return 1
        fi
        "$OUT_BASE/$_name-host" > "$OUT_BASE/$_name-host.log" 2>&1
        _rc=$?
        _checks=$(grep -c "^CHECK " "$OUT_BASE/$_name-host.log" || true)
        echo "HOST $_name rc=$_rc checks=$_checks"
        if [ "$_rc" -ne 0 ] || [ "$_checks" -ne "$_want" ] ||
            ! grep -q "^SUMMARY $_name fails=0$" "$OUT_BASE/$_name-host.log"; then
            grep "^CHECK .*: FAIL$\|^SUMMARY " "$OUT_BASE/$_name-host.log" >&2 || true
            return 1
        fi
    done

    echo "=== [host] Enum values compile-time check (arm64 and x86_64 macOS SDK) ==="
    for _ha in arm64 x86_64; do
        if xcrun --sdk macosx clang -arch "$_ha" -isysroot "$_host_sdk" \
            -mmacosx-version-min=11.0 -fobjc-arc -Wall -Wextra \
            -Wno-deprecated-declarations -fsyntax-only \
            "$ROOT/tools/tests/apitests/appkit/appkit_enum_values_arch_check.m" \
            > "$OUT_BASE/appkit_enum_values_arch_check-sdk-$_ha.log" 2>&1; then
            _enum_rc=0
        else
            _enum_rc=$?
        fi
        echo "HOST appkit_enum_values_arch_check sdk_arch=$_ha rc=$_enum_rc"
        if [ "$_enum_rc" -ne 0 ]; then
            cat "$OUT_BASE/appkit_enum_values_arch_check-sdk-$_ha.log" >&2
            return 1
        fi
    done
}

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _tr="aarch64-apple-darwin"
        _mka="arm64"
        _extra_cflags=""
        _base_sys="$BUILD/sysroot-arm64"
        _base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ -d "$_base_sdk" ] || _base_sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _ta="x86_64"
        _tr="x86_64-apple-darwin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2 -Wno-incompatible-sysroot"
        _base_sys="$BUILD/sysroot-amd64"
        _base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        [ -d "$_base_sdk/usr/include" ] || _base_sdk="$BUILD/sdk-edenos-amd64"
        [ -d "$_base_sdk/usr/include" ] || _base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk"
        [ -d "$_base_sdk/usr/include" ] || _base_sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-amd64.sdk"
    fi
    if [ "$_arch" = "arm64" ]; then
        _mka="arm64"
    else
        _mka="x86_64"
    fi
    [ -d "$_base_sys" ] || gate_die "[$_arch] missing base sysroot: $_base_sys"
    [ -d "$_base_sdk" ] || gate_die "[$_arch] missing base SDK: $_base_sdk"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    _work="$WORK_DIR/$_arch"
    _sys="$_work/sysroot"
    _sdk="$_work/sdk"
    _obj="$_work/obj"
    mkdir -p "$_work/tools"

    echo "=== [$_arch] Cloning shared sysroot and SDK into private copies ==="
    cp -cR "$_base_sys" "$_sys" 2>/dev/null || cp -R "$_base_sys" "$_sys"
    cp -cR "$_base_sdk" "$_sdk" 2>/dev/null || cp -R "$_base_sdk" "$_sdk"
    if [ -d "$_sys/usr/lib/swift" ]; then
        if [ -L "$_sdk/usr/lib/swift" ]; then
            rm -f "$_sdk/usr/lib/swift"
        fi
        mkdir -p "$_sdk/usr/lib/swift"
        rm -f "$_sdk/usr/lib/swift"/*.tbd 2>/dev/null || true
        cp -Rn "$_sys/usr/lib/swift/." "$_sdk/usr/lib/swift/" 2>/dev/null || true
    fi
    _arm_sdk_inc="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include"
    if [ ! -f "$_sdk/usr/include/unicode/udat.h" ]; then
        if [ -d "$_arm_sdk_inc/unicode" ]; then
            mkdir -p "$_sdk/usr/include"
            rm -rf "$_sdk/usr/include/unicode"
            cp -R "$_arm_sdk_inc/unicode" "$_sdk/usr/include/unicode"
        elif [ -d "$_sys/usr/include/unicode" ]; then
            mkdir -p "$_sdk/usr/include"
            rm -rf "$_sdk/usr/include/unicode"
            cp -R "$_sys/usr/include/unicode" "$_sdk/usr/include/unicode"
        fi
    fi
    if [ "$_arch" = "amd64" ] && [ -d "$_arm_sdk_inc" ]; then
        if ! grep -q "__BRIDGEOS_UNAVAILABLE" "$_sdk/usr/include/Availability.h" 2>/dev/null; then
            rm -f "$_sdk/usr/include"/Availability*.h
            cp "$_arm_sdk_inc"/Availability*.h "$_sdk/usr/include/" 2>/dev/null || true
        fi
        if ! grep -q "OBJC2_UNAVAILABLE" "$_sdk/usr/include/objc/objc-api.h" 2>/dev/null; then
            rm -rf "$_sdk/usr/include/objc"
            cp -R "$_arm_sdk_inc/objc" "$_sdk/usr/include/objc"
        fi
        if [ -f "$_sdk/usr/include/malloc/_malloc_type.h" ] && [ -d "$_arm_sdk_inc/malloc" ]; then
            rm -rf "$_sdk/usr/include/malloc"
            cp -R "$_arm_sdk_inc/malloc" "$_sdk/usr/include/malloc"
        fi
        if [ ! -f "$_sdk/usr/include/sys/fbio.h" ] && [ -f "$_arm_sdk_inc/sys/fbio.h" ]; then
            if [ -L "$_sdk/usr/include/sys" ]; then
                _sys_target=$(readlink "$_sdk/usr/include/sys")
                rm -f "$_sdk/usr/include/sys"
                cp -R "$_sys_target" "$_sdk/usr/include/sys"
            fi
            cp "$_arm_sdk_inc/sys/fbio.h" "$_sdk/usr/include/sys/fbio.h"
        fi
        if [ -L "$_sdk/System/Library/Frameworks/OpenGL.framework" ] && [ -d "$_sys/System/Library/Frameworks/OpenGL.framework/Headers" ]; then
            rm -f "$_sdk/System/Library/Frameworks/OpenGL.framework"
            cp -cR "$_sys/System/Library/Frameworks/OpenGL.framework" "$_sdk/System/Library/Frameworks/OpenGL.framework" 2>/dev/null || \
                cp -R "$_sys/System/Library/Frameworks/OpenGL.framework" "$_sdk/System/Library/Frameworks/OpenGL.framework"
        fi
        _arm_iokit="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/System/Library/Frameworks/IOKit.framework"
        if [ ! -f "$_sdk/System/Library/Frameworks/IOKit.framework/PrivateHeaders/hidobjc/hidobjcbase.h" ] && [ -d "$_arm_iokit/Headers" ]; then
            if [ -L "$_sdk/System/Library/Frameworks/IOKit.framework" ]; then
                rm -f "$_sdk/System/Library/Frameworks/IOKit.framework"
                cp -cR "$_sys/System/Library/Frameworks/IOKit.framework" "$_sdk/System/Library/Frameworks/IOKit.framework" 2>/dev/null || \
                    cp -R "$_sys/System/Library/Frameworks/IOKit.framework" "$_sdk/System/Library/Frameworks/IOKit.framework"
            fi
            mkdir -p "$_sdk/System/Library/Frameworks/IOKit.framework/Versions/A/Headers"
            cp -R "$_arm_iokit/Headers/." "$_sdk/System/Library/Frameworks/IOKit.framework/Versions/A/Headers/"
            if [ -d "$_arm_iokit/PrivateHeaders" ]; then
                mkdir -p "$_sdk/System/Library/Frameworks/IOKit.framework/Versions/A/PrivateHeaders"
                cp -R "$_arm_iokit/PrivateHeaders/." "$_sdk/System/Library/Frameworks/IOKit.framework/Versions/A/PrivateHeaders/"
                ln -sf Versions/A/PrivateHeaders "$_sdk/System/Library/Frameworks/IOKit.framework/PrivateHeaders"
            fi
        fi
        if [ ! -e "$_sdk/usr/lib/system/libCrashReporterClient.dylib" ] && [ -d "$_sys/usr/lib/system" ]; then
            if [ -L "$_sdk/usr/lib/system" ]; then
                _syslib_target=$(readlink "$_sdk/usr/lib/system")
                rm -f "$_sdk/usr/lib/system"
                cp -R "$_syslib_target" "$_sdk/usr/lib/system"
            fi
            mkdir -p "$_sdk/usr/lib/system"
            cp -R "$_sys/usr/lib/system/." "$_sdk/usr/lib/system/" 2>/dev/null || true
        fi
    fi
    for _sd in "obj-swift-foundation-$_arch" "obj-swift-overlays-$_arch"; do
        if [ ! -e "$_work/$_sd" ]; then
            if [ -d "$BUILD/$_sd" ]; then
                ln -s "$BUILD/$_sd" "$_work/$_sd"
            elif [ -d "$ROOT/../../build/$_sd" ]; then
                ln -s "$ROOT/../../build/$_sd" "$_work/$_sd"
            fi
        fi
    done

    _ccache=$(command -v ccache 2>/dev/null || true)
    for _tool in clang clang++; do
        if [ -n "$_ccache" ]; then
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$BUILD" "$_ccache" "$TC" "$_tool" "$_tr" > "$_work/tools/$_tool-$_arch"
        else
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$TC" "$_tool" "$_tr" > "$_work/tools/$_tool-$_arch"
        fi
        chmod +x "$_work/tools/$_tool-$_arch"
    done

    echo "=== [$_arch] Building Frameworks/Foundation, Frameworks/AppKit, and PrivateFrameworks/UIFoundation into private sysroot ==="
    if ! (
        if [ "$_arch" = "amd64" ] && [ -d "$ROOT/out/amd64-bringup/bin" ]; then
            export PATH="$ROOT/out/amd64-bringup/bin:$PATH"
        fi
        export CC="$_work/tools/clang-$_arch" CXX="$_work/tools/clang++-$_arch"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
        unset MACOSX_DEPLOYMENT_TARGET
        if [ "$_arch" = "arm64" ]; then
            VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
            set --
            export SUBDIR=""
            for v in $VARS; do
                val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
                [ -z "$val" ] || set -- "$@" "$v=$val"
            done
            unset SUBDIR
            set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" \
                MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            bmake -C "$ROOT/Frameworks/Foundation" "$@" -j4 all &&
            bmake -C "$ROOT/Frameworks/QuartzCore" "$@" -j4 all &&
            bmake -C "$ROOT/Frameworks/SkyLight" "$@" -j4 all &&
            bmake -C "$ROOT/Frameworks/AppKit" "$@" -j4 all &&
            bmake -C "$ROOT/PrivateFrameworks/UIFoundation" "$@" -j4 all
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="Frameworks/Foundation" all &&
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="Frameworks/QuartzCore" all &&
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="Frameworks/SkyLight" all &&
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="Frameworks/AppKit" all &&
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="PrivateFrameworks/UIFoundation" all
        fi
    ) > "$_out/build-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] Foundation/AppKit/UIFoundation build failed"
    fi

    _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_ak" ] || _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
    _sdk_ak="$_sdk/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_sdk_ak" ] || _sdk_ak="$_sdk/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
    _obj_ak=$(find "$_obj" -type f -path '*/AppKit.framework/Versions/C/AppKit' -print 2>/dev/null | head -n 1 || true)
    if [ ! -f "$_ak" ] || [ ! -f "$_sdk_ak" ] || [ -z "$_obj_ak" ] || [ ! -f "$_obj_ak" ]; then
        rm -rf "$_work"
        gate_die "[$_arch] built AppKit missing (sysroot=$_ak sdk=$_sdk_ak obj=${_obj_ak:-none})"
    fi
    _built_sha=$(shasum -a 256 "$_ak" | awk '{print $1}')
    _sdk_sha=$(shasum -a 256 "$_sdk_ak" | awk '{print $1}')
    _obj_sha=$(shasum -a 256 "$_obj_ak" | awk '{print $1}')
    if [ "$_built_sha" != "$_sdk_sha" ] || [ "$_built_sha" != "$_obj_sha" ]; then
        rm -rf "$_work"
        gate_die "[$_arch] private sysroot AppKit does not match the working-tree build"
    fi
    printf '%s\n' "$_built_sha" > "$_out/expected-appkit.sha"
    echo "APPKIT-2-ABI-ENCODINGS-BUILD [$_arch] appkit_sha=$_built_sha"
    gate_verify_bin "$_arch" "$_ak"
    _fd="$_sys/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -f "$_fd" ] && gate_verify_bin "$_arch" "$_fd"

    if [ "$_arch" = "arm64" ]; then
        echo "=== [arm64] Running full ABI parity audit (methods + exported constants) ==="
        if ! python3 "$ROOT/tools/tests/abi_parity_audit.py" \
            --sysroot "$_sys" --mode all \
            --method-allowlist "$ROOT/tools/tests/abi-encoding.allowlist" \
            --const-allowlist "$ROOT/tools/tests/abi-constants.allowlist" \
            --save-methods "$_out/abi-methods-mismatches.tsv" \
            --save-constants "$_out/abi-constants-mismatches.tsv" \
            > "$_out/abi-parity-audit.log" 2>&1; then
            cat "$_out/abi-parity-audit.log" >&2
            [ -s "$_out/abi-methods-mismatches.tsv" ] && head -n 40 "$_out/abi-methods-mismatches.tsv" >&2
            [ -s "$_out/abi-constants-mismatches.tsv" ] && head -n 40 "$_out/abi-constants-mismatches.tsv" >&2
            rm -rf "$_work"
            gate_die "[arm64] ABI parity audit failed (method or constant mismatches found)"
        fi
        cat "$_out/abi-parity-audit.log"
        echo "CHECK arm64-abi-parity-audit: PASS"
    fi

    echo "=== [$_arch] Cross-compiling EdenOS text-block/text-table/help-manager/toolbar-item probes ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share"
    _probes=""
    for _name in appkit_nsaccessibilitycustomaction_test appkit_nsaccessibilityelement_test appkit_nsaffinetransform_test appkit_nsanimationcontext_test appkit_nsbezierpath_test appkit_nscollectionlayoutanchor_test appkit_nscollectionlayoutboundarysupplementaryitem_test appkit_nscollectionlayoutdecorationitem_test appkit_nscollectionlayoutdimension_test appkit_nscollectionlayoutedgespacing_test appkit_nscollectionlayoutgroup_test appkit_nscollectionlayoutitem_test appkit_nscollectionlayoutsection_test appkit_nscollectionlayoutsize_test appkit_nscollectionlayoutspacing_test appkit_nscollectionlayoutsupplementaryitem_test appkit_nscollectionviewcompositionallayoutconfiguration_test appkit_nscollectionviewlayoutattributes_test appkit_nscolorlist_test appkit_nscolorspace_test appkit_nscursor_test appkit_nsdraggingimagecomponent_test appkit_nsdraggingitem_test appkit_nsglyphinfo_test appkit_nsgradient_test appkit_nshelpmanager_test appkit_nsimagesymbolconfiguration_test appkit_nspasteboarditem_test appkit_nsscrubberlayoutattributes_test appkit_nsshadow_test appkit_nssound_test appkit_nsstoryboardsegue_test appkit_nstextblock_test appkit_nstextlist_test appkit_nstexttab_test appkit_nstexttable_test appkit_nstexttableblock_test appkit_nstoolbaritem_test appkit_nstrackingarea_test appkit_nsworkspaceopenconfiguration_test; do
        _probe="HB-APPKIT-2-abi-encodings-$_name-probe"
        if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fobjc-arc -DEDEN_GUEST_BUILD=1 \
            -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
            $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
            --ld-path="$TC/usr/bin/ld64" \
            -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
            -isystem "$_sys/usr/include" \
            -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
            -F"$_sys/System/Library/Frameworks" \
            -F"$_sys/System/Library/PrivateFrameworks" \
            "$ROOT/tools/tests/apitests/appkit/$_name.m" \
            -framework AppKit -framework Foundation -framework CoreFoundation -lobjc -lSystem \
            -o "$_sys/usr/local/bin/$_probe" >> "$_out/build-probe-$_arch.log" 2>&1; then
            tail -n 60 "$_out/build-probe-$_arch.log" >&2
            rm -rf "$_work"
            gate_die "[$_arch] $_name probe build failed"
        fi
        chmod 755 "$_sys/usr/local/bin/$_probe"
        _probes="$_probes $_sys/usr/local/bin/$_probe"
    done
    echo "=== [$_arch] Compiling NSTextAlignment archive/draw probes and enum checks ==="
    for _extra_name in appkit_nstextalignment_archive_test appkit_nstextalignment_draw_test appkit_scoreboard_missing_methods_test; do
        _probe="HB-APPKIT-2-abi-encodings-$_extra_name-probe"
        if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fobjc-arc -DEDEN_GUEST_BUILD=1 \
            -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
            $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
            --ld-path="$TC/usr/bin/ld64" \
            -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
            -isystem "$_sys/usr/include" \
            -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
            -F"$_sys/System/Library/Frameworks" \
            -F"$_sys/System/Library/PrivateFrameworks" \
            "$ROOT/tools/tests/apitests/appkit/$_extra_name.m" \
            -framework AppKit -framework Foundation -framework CoreFoundation -lobjc -lSystem \
            -o "$_sys/usr/local/bin/$_probe" >> "$_out/build-probe-$_arch.log" 2>&1; then
            tail -n 60 "$_out/build-probe-$_arch.log" >&2
            rm -rf "$_work"
            gate_die "[$_arch] $_extra_name probe build failed"
        fi
        chmod 755 "$_sys/usr/local/bin/$_probe"
        _probes="$_probes $_sys/usr/local/bin/$_probe"
    done
    echo "=== [$_arch] Compiling NSTextBlock and NSTextTable layout probes ==="
    for _layout_name in appkit_nstextblock_layout_test appkit_nstexttable_layout_test; do
        _probe="HB-APPKIT-2-abi-encodings-$_layout_name-probe"
        if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fno-objc-arc -DEDEN_GUEST_BUILD=1 \
            -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness -Wno-nonnull \
            $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
            --ld-path="$TC/usr/bin/ld64" \
            -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
            -isystem "$_sys/usr/include" \
            -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
            -F"$_sys/System/Library/Frameworks" \
            -F"$_sys/System/Library/PrivateFrameworks" \
            "$ROOT/tools/tests/apitests/appkit/$_layout_name.m" \
            -framework AppKit -framework Foundation -framework CoreFoundation -framework CoreGraphics -lobjc -lSystem \
            -o "$_sys/usr/local/bin/$_probe" >> "$_out/build-probe-$_arch.log" 2>&1; then
            tail -n 60 "$_out/build-probe-$_arch.log" >&2
            rm -rf "$_work"
            gate_die "[$_arch] $_layout_name probe build failed"
        fi
        chmod 755 "$_sys/usr/local/bin/$_probe"
        _probes="$_probes $_sys/usr/local/bin/$_probe"
    done
    if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fobjc-arc -DEDEN_GUEST_BUILD=1 \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
        -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" -fsyntax-only \
        "$ROOT/tools/tests/apitests/appkit/appkit_enum_values_arch_check.m" \
        > "$_out/build-enum-check-$_arch.log" 2>&1; then
        cat "$_out/build-enum-check-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] enum value compile-time check failed"
    fi
    echo "CHECK $_arch-enum-values-compile: PASS"

    echo "=== [$_arch] Compiling macOS SDK NSShadow/NSTextTab readback probe ==="
    _sdk_arch="arm64"
    [ "$_arch" = "arm64" ] || _sdk_arch="x86_64"
    _host_sdk=$(xcrun --show-sdk-path)
    _sdk_probe="HB-APPKIT-2-abi-encodings-sdk-probe"
    if ! xcrun --sdk macosx clang -arch "$_sdk_arch" -isysroot "$_host_sdk" \
        -mmacosx-version-min=11.0 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsshadow_nstexttab_sdk_test.m" \
        -framework AppKit -framework Foundation \
        -o "$_sys/usr/local/bin/$_sdk_probe" >> "$_out/build-sdk-probe-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-sdk-probe-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] macOS SDK NSShadow/NSTextTab probe build failed"
    fi
    chmod 755 "$_sys/usr/local/bin/$_sdk_probe"
    _probes="$_probes $_sys/usr/local/bin/$_sdk_probe"

    echo "=== [$_arch] Compiling macOS SDK ABI parity probe (scroll/paragraph/table/print/bitmap) ==="
    _parity_probe="HB-APPKIT-2-abi-encodings-abi-sdk-parity-probe"
    if ! xcrun --sdk macosx clang -arch "$_sdk_arch" -isysroot "$_host_sdk" \
        -mmacosx-version-min=11.0 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        "$ROOT/tools/tests/apitests/appkit/appkit_abi_sdk_parity_test.m" \
        -framework AppKit -framework Foundation \
        -o "$_sys/usr/local/bin/$_parity_probe" >> "$_out/build-sdk-probe-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-sdk-probe-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] macOS SDK ABI parity probe build failed"
    fi
    chmod 755 "$_sys/usr/local/bin/$_parity_probe"
    _probes="$_probes $_sys/usr/local/bin/$_parity_probe"
    if [ -f "$OUT_BASE/appkit_abi_sdk_parity_test-host.vals" ]; then
        cp "$OUT_BASE/appkit_abi_sdk_parity_test-host.vals" \
            "$_sys/usr/local/share/appkit_abi_sdk_parity_test-host.vals"
    fi
    # shellcheck disable=SC2086
    gate_verify_bin "$_arch" $_probes
    echo "CHECK $_arch-build-verify: PASS"

}

stage_guest_cmds() {
    _sys="$1"
    _expected="$2"
    mkdir -p "$_sys/usr/local/share"
    printf '%s\n' "$_expected" > "$_sys/usr/local/share/HB-APPKIT-2-abi-encodings.sha"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== APPKIT-2-ABI-ENCODINGS-GUEST: image AppKit matches working-tree build ==="
EXPECTED=$(cat /usr/local/share/HB-APPKIT-2-abi-encodings.sha 2>/dev/null || true)
GOT=$(shasum -a 256 /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit 2>/dev/null || true)
GOT=${GOT%% *}
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_sha=$GOT expected=$EXPECTED"
if [ -n "$EXPECTED" ] && [ -n "$GOT" ] && [ "$GOT" = "$EXPECTED" ]; then
    echo "CHECK image-appkit-matches-build: PASS"
else
    echo "CHECK image-appkit-matches-build: FAIL"
    FAILS=$((FAILS + 1))
fi

TESTS_RUN=0
EXPECTED_TESTS=40
MISSING_TOTAL=0
for _spec in \
        "appkit_nsaccessibilitycustomaction_test:13" \
        "appkit_nsaccessibilityelement_test:33" \
        "appkit_nsaffinetransform_test:19" \
        "appkit_nsanimationcontext_test:41" \
        "appkit_nsbezierpath_test:24" \
        "appkit_nscollectionlayoutanchor_test:14" \
        "appkit_nscollectionlayoutboundarysupplementaryitem_test:26" \
        "appkit_nscollectionlayoutdecorationitem_test:19" \
        "appkit_nscollectionlayoutdimension_test:12" \
        "appkit_nscollectionlayoutedgespacing_test:10" \
        "appkit_nscollectionlayoutgroup_test:16" \
        "appkit_nscollectionlayoutitem_test:22" \
        "appkit_nscollectionlayoutsection_test:25" \
        "appkit_nscollectionlayoutsize_test:9" \
        "appkit_nscollectionlayoutspacing_test:9" \
        "appkit_nscollectionlayoutsupplementaryitem_test:23" \
        "appkit_nscollectionviewcompositionallayoutconfiguration_test:13" \
        "appkit_nscollectionviewlayoutattributes_test:32" \
        "appkit_nscolorlist_test:21" \
        "appkit_nscolorspace_test:18" \
        "appkit_nscursor_test:27" \
        "appkit_nsdraggingimagecomponent_test:14" \
        "appkit_nsdraggingitem_test:23" \
        "appkit_nsglyphinfo_test:25" \
        "appkit_nsgradient_test:23" \
        "appkit_nshelpmanager_test:42" \
        "appkit_nsimagesymbolconfiguration_test:26" \
        "appkit_nspasteboarditem_test:24" \
        "appkit_nsscrubberlayoutattributes_test:21" \
        "appkit_nsshadow_test:21" \
        "appkit_nssound_test:37" \
        "appkit_nsstoryboardsegue_test:24" \
        "appkit_nstextblock_test:110" \
        "appkit_nstextlist_test:85" \
        "appkit_nstexttab_test:26" \
        "appkit_nstexttable_test:45" \
        "appkit_nstexttableblock_test:44" \
        "appkit_nstoolbaritem_test:133" \
        "appkit_nstrackingarea_test:23" \
        "appkit_nsworkspaceopenconfiguration_test:23"; do
    _name=${_spec%%:*}
    _want=${_spec##*:}
    TESTS_RUN=$((TESTS_RUN + 1))
    /usr/local/bin/HB-APPKIT-2-abi-encodings-$_name-probe > /tmp/$_name.out 2>/tmp/$_name.err
    RC=$?
    CHECKS=$(grep -c "^CHECK " /tmp/$_name.out 2>/dev/null || true)
    echo "APPKIT-2-ABI-ENCODINGS-GUEST $_name rc=$RC checks=$CHECKS"
    cat /tmp/$_name.out /tmp/$_name.err 2>/dev/null | grep "^TYPE_ENCODING" || true
    grep -i "unimplemented" /tmp/$_name.err 2>/dev/null || true
    _mcount=0
    while IFS= read -r _line; do
        case "$_line" in
            TYPE_ENCODING_MISSING_COUNT*) _mcount=${_line##*=} ;;
        esac
    done < /tmp/$_name.err 2>/dev/null
    case "$_mcount" in ''|*[!0-9]*) _mcount=0 ;; esac
    MISSING_TOTAL=$((MISSING_TOTAL + _mcount))
    if [ "$RC" -ne 0 ]; then
        grep "^CHECK .*: FAIL$" /tmp/$_name.out || true
        grep "^SUMMARY " /tmp/$_name.out || true
        FAILS=$((FAILS + 1))
    fi
    if [ "$CHECKS" -ne "$_want" ]; then
        echo "APPKIT-2-ABI-ENCODINGS-GUEST $_name expected_checks=$_want"
        FAILS=$((FAILS + 1))
    fi
    grep -q "^SUMMARY $_name fails=0$" /tmp/$_name.out || FAILS=$((FAILS + 1))
done
echo "APPKIT-2-ABI-ENCODINGS-GUEST tests_run=$TESTS_RUN expected=$EXPECTED_TESTS"
[ "$TESTS_RUN" -eq "$EXPECTED_TESTS" ] || FAILS=$((FAILS + 1))
echo "APPKIT-2-ABI-ENCODINGS-GUEST type_encoding_missing_total=$MISSING_TOTAL"
/usr/local/bin/HB-APPKIT-2-abi-encodings-sdk-probe > /tmp/appkit_nsshadow_nstexttab_sdk_test.out 2>/tmp/appkit_nsshadow_nstexttab_sdk_test.err
SDK_RC=$?
SDK_CHECKS=$(grep -c "^CHECK " /tmp/appkit_nsshadow_nstexttab_sdk_test.out 2>/dev/null || true)
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nsshadow_nstexttab_sdk_test rc=$SDK_RC checks=$SDK_CHECKS"
if [ "$SDK_RC" -ne 0 ]; then
    grep "^CHECK .*: FAIL$" /tmp/appkit_nsshadow_nstexttab_sdk_test.out || true
    grep "^SUMMARY " /tmp/appkit_nsshadow_nstexttab_sdk_test.out || true
    FAILS=$((FAILS + 1))
fi
if [ "$SDK_CHECKS" -ne 20 ]; then
    echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nsshadow_nstexttab_sdk_test expected_checks=20"
    FAILS=$((FAILS + 1))
fi
grep -q "^SUMMARY appkit_nsshadow_nstexttab_sdk_test fails=0$" /tmp/appkit_nsshadow_nstexttab_sdk_test.out || FAILS=$((FAILS + 1))

/usr/local/bin/HB-APPKIT-2-abi-encodings-abi-sdk-parity-probe > /tmp/appkit_abi_sdk_parity_test.out 2>/tmp/appkit_abi_sdk_parity_test.err
PARITY_RC=$?
PARITY_CHECKS=$(grep -c "^CHECK " /tmp/appkit_abi_sdk_parity_test.out 2>/dev/null || true)
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_abi_sdk_parity_test rc=$PARITY_RC checks=$PARITY_CHECKS"
if [ "$PARITY_RC" -ne 0 ] || [ "$PARITY_CHECKS" -ne 36 ] ||
    ! grep -q "^SUMMARY appkit_abi_sdk_parity_test fails=0$" /tmp/appkit_abi_sdk_parity_test.out; then
    cat /tmp/appkit_abi_sdk_parity_test.out /tmp/appkit_abi_sdk_parity_test.err 2>/dev/null || true
    FAILS=$((FAILS + 1))
fi
grep "^VAL " /tmp/appkit_abi_sdk_parity_test.out > /tmp/appkit_abi_sdk_parity_test-guest.vals 2>/dev/null || true
if [ -f /usr/local/share/appkit_abi_sdk_parity_test-host.vals ]; then
    if diff -u /usr/local/share/appkit_abi_sdk_parity_test-host.vals /tmp/appkit_abi_sdk_parity_test-guest.vals > /tmp/appkit_abi_sdk_parity_test.diff 2>&1; then
        echo "CHECK guest-abi-sdk-parity-matches-macos: PASS"
    else
        echo "CHECK guest-abi-sdk-parity-matches-macos: FAIL"
        cat /tmp/appkit_abi_sdk_parity_test.diff 2>/dev/null || true
        FAILS=$((FAILS + 1))
    fi
else
    echo "CHECK guest-abi-sdk-parity-matches-macos: FAIL (missing host vals)"
    FAILS=$((FAILS + 1))
fi

/usr/local/bin/HB-APPKIT-2-abi-encodings-appkit_nstextalignment_archive_test-probe /usr/local/share/align-fixtures > /tmp/appkit_nstextalignment_archive_test.out 2>/tmp/appkit_nstextalignment_archive_test.err
ALIGN_ARCHIVE_RC=$?
ALIGN_ARCHIVE_CHECKS=$(grep -c "^CHECK " /tmp/appkit_nstextalignment_archive_test.out 2>/dev/null || true)
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nstextalignment_archive_test rc=$ALIGN_ARCHIVE_RC checks=$ALIGN_ARCHIVE_CHECKS"
if [ "$ALIGN_ARCHIVE_RC" -ne 0 ]; then
    grep "^CHECK .*: FAIL$" /tmp/appkit_nstextalignment_archive_test.out || true
    grep "^SUMMARY " /tmp/appkit_nstextalignment_archive_test.out || true
    cat /tmp/appkit_nstextalignment_archive_test.err 2>/dev/null || true
    FAILS=$((FAILS + 1))
fi
if [ "$ALIGN_ARCHIVE_CHECKS" -ne 10 ]; then
    echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nstextalignment_archive_test expected_checks=10"
    FAILS=$((FAILS + 1))
fi
grep -q "^SUMMARY appkit_nstextalignment_archive_test fails=0$" /tmp/appkit_nstextalignment_archive_test.out || FAILS=$((FAILS + 1))

/usr/local/bin/HB-APPKIT-2-abi-encodings-appkit_nstextalignment_draw_test-probe > /tmp/appkit_nstextalignment_draw_test.out 2>/tmp/appkit_nstextalignment_draw_test.err
ALIGN_DRAW_RC=$?
ALIGN_DRAW_CHECKS=$(grep -c "^CHECK " /tmp/appkit_nstextalignment_draw_test.out 2>/dev/null || true)
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nstextalignment_draw_test rc=$ALIGN_DRAW_RC checks=$ALIGN_DRAW_CHECKS"
if [ "$ALIGN_DRAW_RC" -ne 0 ]; then
    grep "^CHECK .*: FAIL$" /tmp/appkit_nstextalignment_draw_test.out || true
    grep "^SUMMARY " /tmp/appkit_nstextalignment_draw_test.out || true
    FAILS=$((FAILS + 1))
fi
if [ "$ALIGN_DRAW_CHECKS" -ne 4 ]; then
    echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_nstextalignment_draw_test expected_checks=4"
    FAILS=$((FAILS + 1))
fi
grep -q "^SUMMARY appkit_nstextalignment_draw_test fails=0$" /tmp/appkit_nstextalignment_draw_test.out || FAILS=$((FAILS + 1))

/usr/local/bin/HB-APPKIT-2-abi-encodings-appkit_scoreboard_missing_methods_test-probe > /tmp/appkit_scoreboard_missing_methods_test.out 2>/tmp/appkit_scoreboard_missing_methods_test.err
SCORE_MISSING_RC=$?
SCORE_MISSING_CHECKS=$(grep -c "^CHECK " /tmp/appkit_scoreboard_missing_methods_test.out 2>/dev/null || true)
echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_scoreboard_missing_methods_test rc=$SCORE_MISSING_RC checks=$SCORE_MISSING_CHECKS"
if [ "$SCORE_MISSING_RC" -ne 0 ]; then
    grep "^CHECK .*: FAIL$" /tmp/appkit_scoreboard_missing_methods_test.out || true
    grep "^SUMMARY " /tmp/appkit_scoreboard_missing_methods_test.out || true
    cat /tmp/appkit_scoreboard_missing_methods_test.err 2>/dev/null || true
    FAILS=$((FAILS + 1))
fi
if [ "$SCORE_MISSING_CHECKS" -ne 74 ]; then
    echo "APPKIT-2-ABI-ENCODINGS-GUEST appkit_scoreboard_missing_methods_test expected_checks=74"
    FAILS=$((FAILS + 1))
fi
grep -q "^SUMMARY appkit_scoreboard_missing_methods_test fails=0$" /tmp/appkit_scoreboard_missing_methods_test.out || FAILS=$((FAILS + 1))

for _spec in \
        "appkit_nstextblock_layout_test:42" \
        "appkit_nstexttable_layout_test:56"; do
    _name=${_spec%%:*}
    _want=${_spec##*:}
    /usr/local/bin/HB-APPKIT-2-abi-encodings-$_name-probe > /tmp/$_name.out 2>/tmp/$_name.err
    _lrc=$?
    _lchecks=$(grep -c "^CHECK " /tmp/$_name.out 2>/dev/null || true)
    echo "APPKIT-2-ABI-ENCODINGS-GUEST $_name rc=$_lrc checks=$_lchecks"
    if [ "$_lrc" -ne 0 ]; then
        grep "^CHECK .*: FAIL$" /tmp/$_name.out || true
        grep "^SUMMARY " /tmp/$_name.out || true
        cat /tmp/$_name.err 2>/dev/null || true
        FAILS=$((FAILS + 1))
    fi
    if [ "$_lchecks" -ne "$_want" ]; then
        echo "APPKIT-2-ABI-ENCODINGS-GUEST $_name expected_checks=$_want"
        FAILS=$((FAILS + 1))
    fi
    grep -q "^SUMMARY $_name fails=0$" /tmp/$_name.out || FAILS=$((FAILS + 1))
done

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "APPKIT-2-ABI-ENCODINGS-GUEST diag_reports=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))
echo "APPKIT-2-ABI-ENCODINGS-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: APPKIT-2-ABI-ENCODINGS-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    for _dir in /opt/homebrew/bin /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    for _dir in /opt/homebrew/share/qemu /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    _work="$WORK_DIR/$_arch"
    _sys="$_work/sysroot"
    _mka="arm64"
    [ "$_arch" = "arm64" ] || _mka="x86_64"
    _expected=$(cat "$_out/expected-appkit.sha" 2>/dev/null || true)
    [ -n "$_expected" ] || gate_die "[$_arch] missing expected AppKit fingerprint"
    [ -d "$_sys" ] || gate_die "[$_arch] missing private sysroot $_sys"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    stage_guest_cmds "$_sys" "$_expected"
    if [ "$_arch" = "arm64" ] && [ -d "$OUT_BASE/align-fixtures" ]; then
        mkdir -p "$_sys/usr/local/share/align-fixtures"
        cp "$OUT_BASE"/align-fixtures/* "$_sys/usr/local/share/align-fixtures/"
    fi
    if ! sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1; then
        gate_release_lock
        rm -rf "$_work"
        tail -n 60 "$_out/mkimage.log" >&2
        gate_die "[$_arch] mkimage failed"
    fi
    gate_release_lock
    rm -rf "$_work"
    trap cleanup_gate INT TERM EXIT

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi
    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qemu" "$_bios" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
if arch == "arm64":
    argv = [qemu_bin, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host",
            "-m", "2G", "-smp", "2", "-bios", edk2_fw,
            "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
            "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
            "-device", "ahci,id=ahci0",
            "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
            "-device", "ide-hd,drive=root,bus=ahci0.0",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
else:
    argv = [qemu_bin, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-device", "virtio-rng-pci",
            "-drive", f"file={esp},format=raw,file.locking=off",
            "-drive", f"file={hfs},format=raw,file.locking=off",
            "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fw}",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
argv += ["-device", "virtio-keyboard-pci,id=vkbd", "-device", "virtio-tablet-pci,id=vtab",
         "-device", "virtio-mouse-pci,id=vmouse", "-snapshot", "-display", "none",
         "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))
buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()
try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: APPKIT-2-ABI-ENCODINGS-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate(); p.wait(timeout=5)
    except Exception:
        try:
            p.kill(); p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(CHECK |PASS |FAIL |SUMMARY |TYPE_ENCODING|APPKIT-2-ABI-ENCODINGS-GUEST)|unimplemented" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "guest gate failed on $_arch"
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "CHECK $_arch-live-gate: PASS"
}

run_host_tests
if [ "$GATE_HOST_ONLY" = "1" ]; then
    rm -rf "$WORK_DIR"
    echo "APPKIT-2-ABI-ENCODINGS-GATE-HOST-PASS"
    exit 0
fi
sh "$ROOT/tools/fleet/host-clang.sh" "$BUILD" || gate_die "native host-clang check failed"
for _a in $GATE_ARCHES; do
    build_arch "$_a"
done
if [ "${BUILD_ONLY:-0}" = "1" ]; then
    rm -rf "$WORK_DIR"
    echo "APPKIT-2-ABI-ENCODINGS-GATE-BUILD-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    if [ "$_a" = "amd64" ]; then
        echo "=== [amd64] compile and verify-bin only (no VM) ==="
        continue
    fi
    run_gate "$_a"
done
rm -rf "$WORK_DIR"
echo "APPKIT-2-ABI-ENCODINGS-GATE-ALL-PASS"
