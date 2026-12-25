#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Ticket: AMD64-BUILD-1 — Verify amd64 builds and gates use a real
# EdenOS-amd64.sdk directory (never a symlink to an arm64 SDK), zero
# libraries in EdenOS-amd64.sdk are arm64-only, AppKit links for x86_64,
# kbuild-amd64.sh has no arm64 fallback, and cold-build-gate.sh derives
# the forbidden arch from --arch.
# Host-only gate: NEVER boots a VM of any architecture.

set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "AMD64-BUILD-1-amd64-sdk" "$@"
gate_arch_vars amd64

PASS=0
FAILS=0

pass() {
    PASS=$((PASS + 1))
    echo "PASS: $1"
}

fail() {
    FAILS=$((FAILS + 1))
    echo "FAIL: $1"
}

BUILD="${EDEN_BUILD_DIR:-$GATE_BUILD}"
GATE_SDK="$EDEN_SDK"
TC_CMAKE="$GATE_ROOT/cmake/toolchains/eden-x86_64.cmake"
KBUILD="$GATE_ROOT/tools/kbuild-amd64.sh"
COLD_GATE="$GATE_ROOT/tools/cold-build-gate.sh"
NINJA_CACHE="$BUILD/ninja-x86_64/CMakeCache.txt"
MACBUILD="$GATE_ROOT/tools/macbuild.sh"
AMD64_SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-amd64-sdk-gate-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT
_missing_build="$_tmp/missing-build"
cat > "$_tmp/print-var.mk" <<'EOF'
include $(MK_INCLUDE)
print:
	@printf '%s\n' '$($(MK_VAR))'
EOF

gate_info "Host-only amd64 SDK gate (build=$BUILD, gate_sdk=$GATE_SDK)"

# (a) Resolve the amd64 SDK used by gate-common.sh and the CMake build;
# FAIL if either is a symlink or resolves to an arm64 SDK.
if [ -L "$GATE_SDK" ]; then
    _gate_sdk_real=$(CDPATH= cd -- "$GATE_SDK" 2>/dev/null && pwd -P || echo "unresolvable")
    fail "gate-common.sh amd64 EDEN_SDK is a symlink ($GATE_SDK -> $_gate_sdk_real)"
elif [ ! -d "$GATE_SDK" ]; then
    fail "gate-common.sh amd64 EDEN_SDK directory missing: $GATE_SDK"
else
    _gate_sdk_real=$(CDPATH= cd -- "$GATE_SDK" && pwd -P)
    case "$_gate_sdk_real" in
        *arm64*|*aarch64*)
            fail "gate-common.sh amd64 EDEN_SDK resolves to an arm64 SDK: $_gate_sdk_real"
            ;;
        */EdenOS-amd64.sdk)
            pass "gate-common.sh amd64 EDEN_SDK is real directory EdenOS-amd64.sdk ($_gate_sdk_real)"
            ;;
        *)
            fail "gate-common.sh amd64 EDEN_SDK is not named EdenOS-amd64.sdk: $_gate_sdk_real"
            ;;
    esac
fi

if [ -f "$NINJA_CACHE" ]; then
    _cache_sdk=$(awk -F= '/^EDEN_SDKROOT:PATH=/{print $2; exit}' "$NINJA_CACHE" || true)
    if [ -z "$_cache_sdk" ]; then
        fail "ninja-x86_64 CMakeCache.txt missing EDEN_SDKROOT"
    elif [ -L "$_cache_sdk" ]; then
        _cache_real=$(CDPATH= cd -- "$_cache_sdk" 2>/dev/null && pwd -P || echo "unresolvable")
        fail "ninja-x86_64 EDEN_SDKROOT is a symlink ($_cache_sdk -> $_cache_real)"
    elif [ ! -d "$_cache_sdk" ]; then
        fail "ninja-x86_64 EDEN_SDKROOT missing on disk: $_cache_sdk"
    else
        _cache_real=$(CDPATH= cd -- "$_cache_sdk" && pwd -P)
        case "$_cache_real" in
            *arm64*|*aarch64*)
                fail "ninja-x86_64 EDEN_SDKROOT resolves to an arm64 SDK: $_cache_real"
                ;;
            */EdenOS-amd64.sdk)
                pass "ninja-x86_64 EDEN_SDKROOT resolves to real EdenOS-amd64.sdk ($_cache_real)"
                ;;
            *)
                fail "ninja-x86_64 EDEN_SDKROOT is not named EdenOS-amd64.sdk: $_cache_real"
                ;;
        esac
    fi
else
    fail "ninja-x86_64 CMakeCache.txt not found at $NINJA_CACHE"
fi

# (b) Verify toolchain, kbuild-amd64.sh, cold-build-gate.sh, and real EdenOS-amd64.sdk folder.
if grep -q 'SDKs/EdenOS-amd64\.sdk' "$TC_CMAKE" && ! grep -q 'SDKs/EdenOS\.sdk' "$TC_CMAKE"; then
    pass "cmake/toolchains/eden-x86_64.cmake points at EdenOS-amd64.sdk"
else
    fail "cmake/toolchains/eden-x86_64.cmake does not point at EdenOS-amd64.sdk"
fi

if grep -Eq '/Users/|/home/|/opt/homebrew' "$TC_CMAKE"; then
    fail "cmake/toolchains/eden-x86_64.cmake contains hardcoded host path"
else
    pass "cmake/toolchains/eden-x86_64.cmake has zero hardcoded host paths"
fi

if grep -q 'SRCSDK=.*ravynOS-arm64\.sdk' "$KBUILD" || grep -q 'SDKs/EdenOS\.sdk' "$KBUILD"; then
    fail "tools/kbuild-amd64.sh still has arm64 or EdenOS.sdk fallback"
else
    pass "tools/kbuild-amd64.sh has no arm64 SDK fallback"
fi

_missing_out=$(EDEN_SDKROOT="$_tmp/missing-amd64.sdk" REPO="$GATE_ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_missing_out" | grep -qi 'amd64 SDK missing'; then
    pass "tools/kbuild-amd64.sh stops with clear error when amd64 SDK is missing"
else
    fail "tools/kbuild-amd64.sh did not stop with clear missing-SDK error"
fi

mkdir -p "$_tmp/real-sdk/usr/include"
ln -s "$_tmp/real-sdk" "$_tmp/sym-amd64.sdk"
_sym_out=$(EDEN_SDKROOT="$_tmp/sym-amd64.sdk" REPO="$GATE_ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_sym_out" | grep -qi 'not a symlink'; then
    pass "tools/kbuild-amd64.sh rejects symlinked amd64 SDK"
else
    fail "tools/kbuild-amd64.sh did not reject symlinked amd64 SDK"
fi

if grep -q 'SDKs/EdenOS-amd64\.sdk' "$COLD_GATE" && ! grep -q 'case "\$_sdk_real"' "$COLD_GATE"; then
    pass "tools/cold-build-gate.sh derives forbidden arch from --arch and targets EdenOS-amd64.sdk"
else
    fail "tools/cold-build-gate.sh does not derive forbidden arch from --arch"
fi

# Negative check: cold-build-gate.sh --arch amd64 must reject symlinked SDK.
_fake_build="$_tmp/fake-build"
mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib"
ln -s ravynOS-arm64.sdk "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
    fail "cold-build-gate.sh --arch amd64 accepted symlinked EdenOS-amd64.sdk"
else
    pass "cold-build-gate.sh --arch amd64 rejects symlinked EdenOS-amd64.sdk"
fi

# Negative check: cold-build-gate.sh --arch amd64 must reject an arm64-only Mach-O inside real EdenOS-amd64.sdk.
_arm64_sample=$(find "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib" -maxdepth 2 -type f -name '*.dylib' 2>/dev/null | head -n 1 || true)
if [ -n "$_arm64_sample" ] && [ -f "$_arm64_sample" ]; then
    rm -f "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
    mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib"
    cp -f "$_arm64_sample" "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib/libarm64_probe.dylib"
    if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
        fail "cold-build-gate.sh --arch amd64 accepted arm64-only Mach-O in EdenOS-amd64.sdk"
    else
        pass "cold-build-gate.sh --arch amd64 rejects arm64-only Mach-O in EdenOS-amd64.sdk"
    fi
else
    fail "cold-build-gate.sh arch-purity negative test skipped: no arm64 dylib sample in ravynOS-arm64.sdk/usr/lib"
fi

# (b2) Evaluate the Makefile, eden-toolchain.mk, macbuild.sh and CMake SDK paths
# directly: every amd64/x86_64 path must resolve to EdenOS-amd64.sdk, stop with
# a clear error when it is missing, and leave arm64 defaults unchanged.
gate_info "[b2] Evaluate Makefile, eden-toolchain, macbuild and CMake SDK paths"

_top_sdk=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$BUILD" -V EDEN_SDKROOT 2>"$_tmp/top.err" || true)
if [ "$_top_sdk" = "$AMD64_SDK" ]; then
    pass "Makefile top-level TARGET_ARCH=x86_64 EDEN_SDKROOT -> EdenOS-amd64.sdk"
else
    fail "Makefile top-level TARGET_ARCH=x86_64 EDEN_SDKROOT='$_top_sdk' (expected '$AMD64_SDK')"
fi
if _top_missing=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$_missing_build" -V EDEN_SDKROOT 2>&1); then
    fail "Makefile top-level accepted missing amd64 SDK (returned '$_top_missing')"
elif printf '%s\n' "$_top_missing" | grep -q 'amd64 SDK missing'; then
    pass "Makefile top-level stops with clear error when amd64 SDK is missing"
else
    fail "Makefile top-level missing-SDK error unclear: $_top_missing"
fi
_top_arm=$(bmake -C "$GATE_ROOT" TARGET_ARCH=arm64 ROOT_BINARY_DIR="$BUILD" -V EDEN_SDKROOT 2>/dev/null || true)
_arm_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
if [ "$_top_arm" = "$_arm_sdk" ]; then
    pass "Makefile top-level TARGET_ARCH=arm64 EDEN_SDKROOT unchanged (EdenOS.sdk)"
else
    fail "Makefile top-level TARGET_ARCH=arm64 EDEN_SDKROOT changed to '$_top_arm' (expected '$_arm_sdk')"
fi

if _tc_sdk=$(env -u EDEN_SDKROOT -u EDEN_BUILD_DIR gmake -s -f "$_tmp/print-var.mk" \
        MK_INCLUDE="$GATE_ROOT/tools/build/eden-toolchain.mk" MK_VAR=EDEN_SDKROOT \
        EDEN_ARCH=amd64 EDEN_BUILD_DIR="$BUILD" print 2>"$_tmp/tc.err"); then
    if [ "$_tc_sdk" = "$AMD64_SDK" ]; then
        pass "tools/build/eden-toolchain.mk EDEN_ARCH=amd64 EDEN_SDKROOT -> EdenOS-amd64.sdk"
    else
        fail "tools/build/eden-toolchain.mk EDEN_ARCH=amd64 EDEN_SDKROOT='$_tc_sdk' (expected '$AMD64_SDK')"
    fi
else
    fail "tools/build/eden-toolchain.mk EDEN_ARCH=amd64 evaluation failed: $(tr '\n' ' ' < "$_tmp/tc.err")"
fi
if _tc_missing=$(env -u EDEN_SDKROOT -u EDEN_BUILD_DIR gmake -s -f "$_tmp/print-var.mk" \
        MK_INCLUDE="$GATE_ROOT/tools/build/eden-toolchain.mk" MK_VAR=EDEN_SDKROOT \
        EDEN_ARCH=amd64 EDEN_BUILD_DIR="$_missing_build" print 2>&1); then
    fail "eden-toolchain.mk accepted missing amd64 SDK (returned '$_tc_missing')"
elif printf '%s\n' "$_tc_missing" | grep -q 'amd64 SDK missing'; then
    pass "tools/build/eden-toolchain.mk stops with clear error when amd64 SDK is missing"
else
    fail "tools/build/eden-toolchain.mk missing-SDK error unclear: $_tc_missing"
fi
_tc_arm=$(env -u EDEN_SDKROOT -u EDEN_BUILD_DIR gmake -s -f "$_tmp/print-var.mk" \
        MK_INCLUDE="$GATE_ROOT/tools/build/eden-toolchain.mk" MK_VAR=EDEN_SDKROOT \
        EDEN_ARCH=arm64 EDEN_BUILD_DIR="$BUILD" print 2>/dev/null || true)
_arm_tc_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
if [ "$_tc_arm" = "$_arm_tc_sdk" ]; then
    pass "tools/build/eden-toolchain.mk EDEN_ARCH=arm64 unchanged (ravynOS-arm64.sdk)"
else
    fail "tools/build/eden-toolchain.mk EDEN_ARCH=arm64 changed to '$_tc_arm' (expected '$_arm_tc_sdk')"
fi

if grep -q 'SDKs/EdenOS-amd64\.sdk' "$MACBUILD" && ! grep -q 'SDKs/EdenOS\.sdk' "$MACBUILD"; then
    pass "tools/macbuild.sh x86_64 sentinel SDK default is EdenOS-amd64.sdk (no arm64 SDK fallback)"
else
    fail "tools/macbuild.sh still defaults x86_64 sentinel SDK to EdenOS.sdk"
fi
if _mb_missing=$(env -u EDEN_SDKROOT EDEN_BUILD_DIR="$_missing_build" sh "$MACBUILD" \
        --target-arch x86_64 --stage version --dry-run --no-preflight --log "$_tmp/mb.log" 2>&1); then
    fail "tools/macbuild.sh accepted missing amd64 SDK"
elif printf '%s\n' "$_mb_missing" | grep -q 'amd64 SDK missing'; then
    pass "tools/macbuild.sh stops with clear error when amd64 SDK is missing"
else
    fail "tools/macbuild.sh missing-SDK error unclear: $(printf '%s\n' "$_mb_missing" | head -n 3)"
fi

cat > "$_tmp/rc-print.mk" <<EOF
include $GATE_ROOT/CoreServices/ReportCrash/Makefile
print:
	@printf '%s\n' '\$(SDK_DIR)'
EOF
if _rc_sdk=$(env -u EDEN_SDKROOT -u SDKROOT gmake -s -C "$GATE_ROOT/CoreServices/ReportCrash" \
        -f "$_tmp/rc-print.mk" ROOT="$GATE_ROOT" BUILD="$BUILD" ARCH=amd64 EDEN_SDKROOT= print 2>"$_tmp/rc.err"); then
    if [ "$_rc_sdk" = "$AMD64_SDK" ]; then
        pass "CoreServices/ReportCrash/Makefile ARCH=amd64 SDK_DIR -> EdenOS-amd64.sdk"
    else
        fail "CoreServices/ReportCrash/Makefile ARCH=amd64 SDK_DIR='$_rc_sdk' (expected '$AMD64_SDK')"
    fi
else
    fail "CoreServices/ReportCrash/Makefile ARCH=amd64 evaluation failed: $(tr '\n' ' ' < "$_tmp/rc.err")"
fi
if _rc_missing=$(env -u EDEN_SDKROOT -u SDKROOT gmake -s -C "$GATE_ROOT/CoreServices/ReportCrash" \
        -f "$_tmp/rc-print.mk" ROOT="$GATE_ROOT" BUILD="$_missing_build" ARCH=amd64 EDEN_SDKROOT= print 2>&1); then
    fail "CoreServices/ReportCrash/Makefile accepted missing amd64 SDK (returned '$_rc_missing')"
elif printf '%s\n' "$_rc_missing" | grep -q 'amd64 SDK missing'; then
    pass "CoreServices/ReportCrash/Makefile stops with clear error when amd64 SDK is missing"
else
    fail "CoreServices/ReportCrash/Makefile missing-SDK error unclear: $_rc_missing"
fi
if _rc_arm=$(env -u EDEN_SDKROOT -u SDKROOT gmake -s -C "$GATE_ROOT/CoreServices/ReportCrash" \
        -f "$_tmp/rc-print.mk" ROOT="$GATE_ROOT" BUILD="$BUILD" ARCH=arm64 EDEN_SDKROOT= print 2>/dev/null || true); then
    _rc_arm_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    if [ "$_rc_arm" = "$_rc_arm_sdk" ]; then
        pass "CoreServices/ReportCrash/Makefile ARCH=arm64 SDK_DIR unchanged (ravynOS-arm64.sdk)"
    else
        fail "CoreServices/ReportCrash/Makefile ARCH=arm64 SDK_DIR changed to '$_rc_arm'"
    fi
fi

if env -u EDEN_SDKROOT EDEN_ROOT="$GATE_ROOT" BUILD_ROOT="$BUILD" sh -c \
        '. "$1/tools/lib/toolchain-env.sh"; eden_toolchain_init amd64 >/dev/null || exit $?; printf "%s\n" "$EDEN_SDKROOT"' \
        sh "$GATE_ROOT" >"$_tmp/te.out" 2>"$_tmp/te.err"; then
    _te_sdk=$(cat "$_tmp/te.out")
    if [ "$_te_sdk" = "$AMD64_SDK" ]; then
        pass "tools/lib/toolchain-env.sh eden_toolchain_init amd64 EDEN_SDKROOT -> EdenOS-amd64.sdk"
    else
        fail "tools/lib/toolchain-env.sh eden_toolchain_init amd64 EDEN_SDKROOT='$_te_sdk' (expected '$AMD64_SDK')"
    fi
else
    fail "tools/lib/toolchain-env.sh eden_toolchain_init amd64 failed: $(tr '\n' ' ' < "$_tmp/te.err")"
fi
if env -u EDEN_SDKROOT EDEN_ROOT="$GATE_ROOT" BUILD_ROOT="$_missing_build" sh -c \
        '. "$1/tools/lib/toolchain-env.sh"; eden_toolchain_init amd64 >/dev/null || exit $?; printf "%s\n" "$EDEN_SDKROOT"' \
        sh "$GATE_ROOT" >"$_tmp/te-missing.out" 2>"$_tmp/te-missing.err"; then
    fail "tools/lib/toolchain-env.sh accepted missing amd64 SDK"
elif grep -q 'amd64 SDK missing' "$_tmp/te-missing.err"; then
    pass "tools/lib/toolchain-env.sh stops with clear error when amd64 SDK is missing"
else
    fail "tools/lib/toolchain-env.sh missing-SDK error unclear: $(tr '\n' ' ' < "$_tmp/te-missing.err")"
fi

if _te_args=$(env -u EDEN_SDKROOT -u BUILD_ROOT -u EDEN_ROOT -u ROOT -u EDEN_BUILD_DIR sh -c \
        '. "$1/tools/lib/toolchain-env.sh"; eden_toolchain_init amd64 "$2" "$3" >/dev/null || exit $?; printf "%s\n" "$EDEN_SDKROOT"' \
        sh "$GATE_ROOT" "$GATE_ROOT" "$BUILD" 2>"$_tmp/te-args.err"); then
    if [ "$_te_args" = "$AMD64_SDK" ]; then
        pass "tools/lib/toolchain-env.sh accepts explicit ROOT/BUILD_ROOT arguments -> EdenOS-amd64.sdk"
    else
        fail "tools/lib/toolchain-env.sh explicit arguments EDEN_SDKROOT='$_te_args' (expected '$AMD64_SDK')"
    fi
else
    fail "tools/lib/toolchain-env.sh explicit ROOT/BUILD_ROOT arguments failed: $(tr '\n' ' ' < "$_tmp/te-args.err")"
fi

_arm64_sdk_override="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
if env -u BUILD_ROOT -u EDEN_ROOT -u ROOT -u EDEN_BUILD_DIR sh -c \
        '. "$1/tools/lib/toolchain-env.sh"; EDEN_SDKROOT="$4"; eden_toolchain_init amd64 "$2" "$3" >/dev/null || exit $?; printf "%s\n" "$EDEN_SDKROOT"' \
        sh "$GATE_ROOT" "$GATE_ROOT" "$BUILD" "$_arm64_sdk_override" >"$_tmp/te-arm64.out" 2>"$_tmp/te-arm64.err"; then
    fail "tools/lib/toolchain-env.sh accepted real arm64 SDK via EDEN_SDKROOT=$_arm64_sdk_override"
elif grep -q 'refusing to fall back to arm64' "$_tmp/te-arm64.err"; then
    pass "tools/lib/toolchain-env.sh rejects real arm64 SDK passed via EDEN_SDKROOT"
else
    fail "tools/lib/toolchain-env.sh arm64 SDK override error unclear: $(tr '\n' ' ' < "$_tmp/te-arm64.err")"
fi

_cmake_probe_src="$_tmp/cmake-sdk-probe"
mkdir -p "$_cmake_probe_src"
printf 'cmake_minimum_required(VERSION 3.20)\nproject(eden_sdk_probe NONE)\n' > "$_cmake_probe_src/CMakeLists.txt"
_cmake_bin=$(command -v cmake 2>/dev/null || true)
_make_bin=$(command -v make 2>/dev/null || true)
if [ -n "$_cmake_bin" ] && [ -n "$_make_bin" ]; then
    if "$_cmake_bin" -S "$_cmake_probe_src" -B "$_tmp/cmake-sdk-probe-build" \
            -G "Unix Makefiles" -DCMAKE_MAKE_PROGRAM="$_make_bin" \
            -DCMAKE_TOOLCHAIN_FILE="$TC_CMAKE" -DEDEN_BUILD_DIR="$BUILD" \
            -DEDEN_SDKROOT="$_arm64_sdk_override" >/dev/null 2>"$_tmp/cmake-sdk-probe.err"; then
        fail "cmake/toolchains/eden-x86_64.cmake accepted real arm64 SDK override"
    elif grep -q 'must be EdenOS-amd64.sdk' "$_tmp/cmake-sdk-probe.err"; then
        pass "cmake/toolchains/eden-x86_64.cmake rejects real arm64 SDK override"
    else
        fail "cmake/toolchains/eden-x86_64.cmake arm64 SDK override error unclear: $(tr '\n' ' ' < "$_tmp/cmake-sdk-probe.err")"
    fi
else
    fail "cmake or make not found for CMake SDK override gate"
fi

_arm64_ancestor_sdk="$_tmp/arm64-ancestor/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
mkdir -p "$_arm64_ancestor_sdk/usr/include"
if env -u BUILD_ROOT -u EDEN_ROOT -u ROOT -u EDEN_BUILD_DIR sh -c \
        '. "$1/tools/lib/toolchain-env.sh"; EDEN_SDKROOT="$4"; eden_toolchain_init amd64 "$2" "$3" >/dev/null || exit $?; printf "%s\n" "$EDEN_SDKROOT"' \
        sh "$GATE_ROOT" "$GATE_ROOT" "$BUILD" "$_arm64_ancestor_sdk" >/dev/null 2>"$_tmp/te-ancestor.err"; then
    pass "tools/lib/toolchain-env.sh accepts valid EdenOS-amd64.sdk under a path containing arm64"
else
    fail "tools/lib/toolchain-env.sh rejected valid SDK under arm64 ancestor: $(tr '\n' ' ' < "$_tmp/te-ancestor.err")"
fi
if "$_cmake_bin" -S "$_cmake_probe_src" -B "$_tmp/cmake-sdk-ancestor-build" \
        -G "Unix Makefiles" -DCMAKE_MAKE_PROGRAM="$_make_bin" \
        -DCMAKE_TOOLCHAIN_FILE="$TC_CMAKE" -DEDEN_BUILD_DIR="$BUILD" \
        -DEDEN_SDKROOT="$_arm64_ancestor_sdk" >/dev/null 2>"$_tmp/cmake-sdk-ancestor.err"; then
    pass "cmake/toolchains/eden-x86_64.cmake accepts valid EdenOS-amd64.sdk under a path containing arm64"
else
    fail "cmake/toolchains/eden-x86_64.cmake rejected valid SDK under arm64 ancestor: $(tr '\n' ' ' < "$_tmp/cmake-sdk-ancestor.err")"
fi

if grep -v '^[[:space:]]*#' "$GATE_ROOT/cmake/targets/40-frameworks.cmake" | grep -q 'out/amd64-sdk'; then
    fail "cmake/targets/40-frameworks.cmake still overrides EDEN_SDKROOT with out/amd64-sdk"
elif grep -q 'set(_eden_fw_sdkroot "${EDEN_SDKROOT}")' "$GATE_ROOT/cmake/targets/40-frameworks.cmake"; then
    pass "cmake/targets/40-frameworks.cmake uses EDEN_SDKROOT (no out/amd64-sdk override)"
else
    fail "cmake/targets/40-frameworks.cmake does not pass EDEN_SDKROOT through"
fi
if grep -v '^[[:space:]]*#' "$GATE_ROOT/cmake/targets/50-userland-and-probes.cmake" | grep -q 'out/amd64-sdk'; then
    fail "cmake/targets/50-userland-and-probes.cmake still overrides EDEN_SDKROOT with out/amd64-sdk"
elif grep -q 'set(_eden_target_sdkroot "${EDEN_SDKROOT}")' "$GATE_ROOT/cmake/targets/50-userland-and-probes.cmake"; then
    pass "cmake/targets/50-userland-and-probes.cmake uses EDEN_SDKROOT (no out/amd64-sdk override)"
else
    fail "cmake/targets/50-userland-and-probes.cmake does not pass EDEN_SDKROOT through"
fi

check_mk_sdk() {
    _label=$1
    _dir=$2
    _var=$3
    _err="$_tmp/mk-err-$(printf '%s' "$_label" | tr -c 'A-Za-z0-9' '_')"
    if _got=$(env -u EDEN_SDKROOT -u SDKROOT -u EDEN_BUILD_DIR -u BUILD -u BUILD_ROOT -u BUILD_DIR -u ROOT_BINARY_DIR \
            gmake -s -C "$GATE_ROOT/$_dir" -f "$_tmp/print-var.mk" \
            MK_INCLUDE="$GATE_ROOT/$_dir/Makefile" MK_VAR="$_var" \
            ROOT="$GATE_ROOT" BUILD="$BUILD" BUILD_ROOT="$BUILD" BUILD_DIR="$BUILD" \
            ROOT_BINARY_DIR="$BUILD" EDEN_BUILD_DIR="$BUILD" MAKEOBJDIRPREFIX="$BUILD" \
            ARCH=amd64 TARGET_ARCH=amd64 EDEN_ARCH=amd64 print 2>"$_err"); then
        if [ "$_got" = "$AMD64_SDK" ]; then
            pass "$_label -> EdenOS-amd64.sdk"
        else
            fail "$_label -> '$_got' (expected '$AMD64_SDK')"
        fi
    else
        fail "$_label evaluation failed: $(tr '\n' ' ' < "$_err")"
    fi
    if _got_missing=$(env -u EDEN_SDKROOT -u SDKROOT -u EDEN_BUILD_DIR -u BUILD -u BUILD_ROOT -u BUILD_DIR -u ROOT_BINARY_DIR \
            gmake -s -C "$GATE_ROOT/$_dir" -f "$_tmp/print-var.mk" \
            MK_INCLUDE="$GATE_ROOT/$_dir/Makefile" MK_VAR="$_var" \
            ROOT="$GATE_ROOT" BUILD="$_missing_build" BUILD_ROOT="$_missing_build" BUILD_DIR="$_missing_build" \
            ROOT_BINARY_DIR="$_missing_build" EDEN_BUILD_DIR="$_missing_build" MAKEOBJDIRPREFIX="$_missing_build" \
            ARCH=amd64 TARGET_ARCH=amd64 EDEN_ARCH=amd64 print 2>&1); then
        fail "$_label accepted missing amd64 SDK (returned '$_got_missing')"
    elif printf '%s\n' "$_got_missing" | grep -q 'amd64 SDK missing'; then
        pass "$_label stops with clear error when amd64 SDK is missing"
    else
        fail "$_label missing-SDK error unclear: $_got_missing"
    fi
}

check_mk_sdk "Frameworks/ServiceManagement/Makefile" Frameworks/ServiceManagement EDEN_SDKROOT
check_mk_sdk "Frameworks/UserNotifications/Makefile" Frameworks/UserNotifications EDEN_SDKROOT
check_mk_sdk "Libraries/libapfs/Makefile" Libraries/libapfs AMD64_SDK
check_mk_sdk "Libraries/VulkanMetal/Makefile" Libraries/VulkanMetal SDK
check_mk_sdk "Libraries/libcompression/Makefile" Libraries/libcompression SDK_DIR
check_mk_sdk "PrivateFrameworks/CoreSymbolication/Makefile" PrivateFrameworks/CoreSymbolication SDK_DIR
check_mk_sdk "Services/coreaudiod/Makefile" Services/coreaudiod SDKROOT
check_mk_sdk "contrib/speexdsp/Makefile" contrib/speexdsp SDKROOT
check_mk_sdk "SysApps/mDNSResponder/Makefile" SysApps/mDNSResponder MDNS_SDKROOT
check_mk_sdk "CoreServices/fseventsd/Makefile" CoreServices/fseventsd SDK_DIR
check_mk_sdk "CoreServices/usernoted/Makefile" CoreServices/usernoted SDK_DIR
check_mk_sdk "Frameworks/FoundationModels/Makefile" Frameworks/FoundationModels SDK_AMD64
check_mk_sdk "CoreServices/eden-modeld/Makefile" CoreServices/eden-modeld SDK_AMD64
check_mk_sdk "BSD/usr.bin/eden-ai-ctl/Makefile" BSD/usr.bin/eden-ai-ctl SDK_AMD64
check_mk_sdk "Libraries/libedentelemetry/Makefile" Libraries/libedentelemetry SDK_DIR
check_mk_sdk "PrivateFrameworks/ktrace/Makefile" PrivateFrameworks/ktrace SDK_DIR

if _zsh_sdk=$(MAKESYSPATH="$GATE_ROOT/BSD/share/mk" bmake -C "$GATE_ROOT/BSD/usr.bin/zsh" \
        TARGET_ARCH=x86_64 MAKEOBJDIRPREFIX="$BUILD" -V EDEN_SDKROOT 2>"$_tmp/zsh.err" || true); then
    if [ "$_zsh_sdk" = "$AMD64_SDK" ]; then
        pass "BSD/usr.bin/zsh/Makefile x86_64 standalone EDEN_SDKROOT -> EdenOS-amd64.sdk"
    else
        fail "BSD/usr.bin/zsh/Makefile x86_64 standalone EDEN_SDKROOT='$_zsh_sdk' (expected '$AMD64_SDK')"
    fi
fi

if grep -Hn 'out/amd64-sdk' \
        "$GATE_ROOT"/tools/build-*.sh "$GATE_ROOT"/tools/lib/toolchain-env.sh \
        "$GATE_ROOT"/contrib/lcms2/build-lcms2.sh "$GATE_ROOT"/Libraries/PlutoSVG/build-plutosvg.sh \
        "$GATE_ROOT"/PrivateFrameworks/CoreUI/build-coreui.sh \
        "$GATE_ROOT"/tools/clt/clt-install.sh 2>/dev/null | grep -v '^[^:]*:[0-9]*:[[:space:]]*#' >/dev/null; then
    fail "production build scripts still contain out/amd64-sdk"
    grep -Hn 'out/amd64-sdk' "$GATE_ROOT"/tools/build-*.sh "$GATE_ROOT"/tools/lib/toolchain-env.sh 2>/dev/null | grep -v '^[^:]*:[0-9]*:[[:space:]]*#' | head -n 10
else
    pass "production build scripts have no out/amd64-sdk fallback"
fi
if grep -q 'SDK=\$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64\.sdk' \
        "$GATE_ROOT/.github/workflows/nightly.yml"; then
    pass "nightly x86_64 GUI job uses EdenOS-amd64.sdk"
else
    fail "nightly x86_64 GUI job still uses EdenOS.sdk (arm64)"
fi

# (c) Verify staged EdenOS-amd64.sdk via lipo/otool: 0 arm64-only libraries, >0 x86_64,
# and AppKit links for x86_64.
AMD64_SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if [ -L "$AMD64_SDK" ] || [ ! -d "$AMD64_SDK/usr/include" ]; then
    fail "EdenOS-amd64.sdk is missing, symlinked, or lacks usr/include: $AMD64_SDK"
else
    pass "EdenOS-amd64.sdk is a real directory with usr/include"

    _bad_list="$_tmp/arm64-only.txt"
    _x64_list="$_tmp/x86_64-libs.txt"
    : > "$_bad_list"
    : > "$_x64_list"

    find "$AMD64_SDK/System/Library" "$AMD64_SDK/usr/lib" -type f \
        ! -name '*.h' ! -name '*.plist' ! -name '*.tbd' ! -name '*.modulemap' \
        ! -name '*.swiftinterface' ! -name '*.swiftdoc' ! -name '*.swiftmodule' \
        ! -name '*.conf' ! -name '*.json' ! -name '*.txt' ! -name '*.sql' 2>/dev/null | \
    while IFS= read -r _f; do
        _info=$(file -b "$_f" 2>/dev/null || true)
        case "$_info" in
            *Mach-O*|*"ar archive"*)
                _lipo=$(lipo -info "$_f" 2>/dev/null || true)
                _check="${_lipo:-$_info}"
                case "$_check" in
                    *arm64*)
                        case "$_check" in
                            *x86_64*) printf '%s (%s)\n' "$_f" "$_check" >> "$_x64_list" ;;
                            *) printf '%s (%s)\n' "$_f" "$_check" >> "$_bad_list" ;;
                        esac
                        ;;
                    *x86_64*)
                        printf '%s (%s)\n' "$_f" "$_check" >> "$_x64_list"
                        ;;
                esac
                ;;
        esac
    done

    _bad_count=$(wc -l < "$_bad_list" | tr -d ' ')
    _x64_count=$(wc -l < "$_x64_list" | tr -d ' ')

    if [ "$_bad_count" -gt 0 ]; then
        fail "EdenOS-amd64.sdk contains $_bad_count arm64-only library/binary file(s)"
        head -n 20 "$_bad_list"
    else
        pass "lipo check: 0 arm64-only libraries in EdenOS-amd64.sdk"
    fi

    if [ "$_x64_count" -gt 0 ]; then
        pass "lipo check: $_x64_count x86_64 Mach-O/archive files in EdenOS-amd64.sdk"
    else
        fail "lipo check: 0 x86_64 files in EdenOS-amd64.sdk"
    fi
fi

if EDEN_BUILD_DIR="$BUILD" sh "$COLD_GATE" --arch amd64 --sdk-check-only; then
    pass "cold-build-gate.sh --arch amd64 --sdk-check-only PASS on $BUILD"
else
    fail "cold-build-gate.sh --arch amd64 --sdk-check-only FAILED on $BUILD"
fi

# (d) Host/target compiler separation and native output architecture checks.
# Never run compiled probes; inspect only their Mach-O slices with lipo.
if _te_vals=$(env -u EDEN_SDKROOT -u BUILD_ROOT -u EDEN_ROOT -u ROOT -u EDEN_BUILD_DIR \
        sh -c '. "$1/tools/lib/toolchain-env.sh"; eden_toolchain_init amd64 "$2" "$3" || exit $?; \
            printf "%s\n" "$HOST_CC" "$HOST_CXX" "$CC_FOR_BUILD" "$BUILD_CC" "$EDEN_CC" "$EDEN_CXX" "$EDEN_NATIVE_CLANG"' \
        sh "$GATE_ROOT" "$GATE_ROOT" "$BUILD" 2>"$_tmp/te-host.err"); then
    _host_cc=$(printf '%s\n' "$_te_vals" | sed -n '1p')
    _host_cxx=$(printf '%s\n' "$_te_vals" | sed -n '2p')
    _cc_build=$(printf '%s\n' "$_te_vals" | sed -n '3p')
    _build_cc=$(printf '%s\n' "$_te_vals" | sed -n '4p')
    _eden_cc=$(printf '%s\n' "$_te_vals" | sed -n '5p')
    _eden_cxx=$(printf '%s\n' "$_te_vals" | sed -n '6p')
    _eden_native=$(printf '%s\n' "$_te_vals" | sed -n '7p')
    if [ "$_host_cc" = "/usr/bin/clang" ] && [ "$_host_cxx" = "/usr/bin/clang++" ] && \
       [ "$_cc_build" = "$_host_cc" ] && [ "$_build_cc" = "$_host_cc" ]; then
        pass "toolchain-env: HOST_CC/HOST_CXX=$_host_cc/$_host_cxx; CC_FOR_BUILD=BUILD_CC=$_host_cc"
    else
        fail "toolchain-env host compiler separation wrong (HOST_CC='$_host_cc' HOST_CXX='$_host_cxx' CC_FOR_BUILD='$_cc_build' BUILD_CC='$_build_cc')"
    fi
    _native_archs=$(lipo -archs "$_eden_native" 2>/dev/null || true)
    case " $_native_archs " in
        *" arm64 "*|*" arm64e "*)
            pass "toolchain-env: target driver $_eden_native is arm64-runnable ($_native_archs)"
            ;;
        *)
            fail "toolchain-env: target driver $_eden_native is not arm64-runnable (archs: ${_native_archs:-unknown})"
            ;;
    esac
    if [ -x "$_eden_cc" ] && grep -Eq -- '--target=x86_64-apple-darwin([[:space:]]|$)' "$_eden_cc" && \
       grep -Fq "$_eden_native" "$_eden_cc" && ! grep -Fq 'llvm-x86_64' "$_eden_cc"; then
        pass "toolchain-env: EDEN_CC wrapper $_eden_cc runs arm64-runnable driver with explicit --target=x86_64-apple-darwin"
    else
        fail "toolchain-env: EDEN_CC wrapper $_eden_cc missing explicit x86_64-apple-darwin target or arm64-runnable in-tree driver"
    fi
    if [ -x "$_eden_cxx" ] && grep -Fq -- "--driver-mode=g++" "$_eden_cxx" && \
       grep -Eq -- '--target=x86_64-apple-darwin([[:space:]]|$)' "$_eden_cxx" && grep -Fq "$_eden_native" "$_eden_cxx"; then
        pass "toolchain-env: EDEN_CXX wrapper $_eden_cxx uses --driver-mode=g++ with explicit --target=x86_64-apple-darwin"
    else
        fail "toolchain-env: EDEN_CXX wrapper $_eden_cxx missing driver-mode or explicit x86_64-apple-darwin target"
    fi

    printf '%s\n' 'int sdk_host_probe(void) { return 42; }' > "$_tmp/sdk-host-probe.c"
    printf '%s\n' 'int sdk_target_probe(void) { return 42; }' > "$_tmp/sdk-target-probe.c"
    printf '%s\n' 'int sdk_cxx_probe() { return 42; }' > "$_tmp/sdk-cxx-probe.cpp"
    _host_out="$_tmp/sdk-host-probe.o"
    _host_cxx_out="$_tmp/sdk-host-cxx-probe.o"
    _target_out="$_tmp/sdk-target-probe.o"
    _target_cxx_out="$_tmp/sdk-target-cxx-probe.o"
    if "$_host_cc" -c "$_tmp/sdk-host-probe.c" -o "$_host_out" 2>"$_tmp/host-probe.err"; then
        _out_archs=$(lipo -archs "$_host_out" 2>/dev/null || true)
        case " $_out_archs " in
            *" arm64 "*|*" arm64e "*)
                pass "lipo: HOST_CC output $_host_out is arm64 ($_out_archs; not executed)"
                ;;
            *)
                fail "lipo: HOST_CC output $_host_out is not arm64 (archs: ${_out_archs:-unknown})"
                ;;
        esac
    else
        fail "HOST_CC failed to compile host probe: $(tr '\n' ' ' < "$_tmp/host-probe.err")"
    fi
    if "$_host_cxx" -c "$_tmp/sdk-cxx-probe.cpp" -o "$_host_cxx_out" 2>"$_tmp/host-cxx-probe.err"; then
        _out_archs=$(lipo -archs "$_host_cxx_out" 2>/dev/null || true)
        case " $_out_archs " in
            *" arm64 "*|*" arm64e "*)
                pass "lipo: HOST_CXX output $_host_cxx_out is arm64 ($_out_archs; not executed)"
                ;;
            *)
                fail "lipo: HOST_CXX output $_host_cxx_out is not arm64 (archs: ${_out_archs:-unknown})"
                ;;
        esac
    else
        fail "HOST_CXX failed to compile host C++ probe: $(tr '\n' ' ' < "$_tmp/host-cxx-probe.err")"
    fi
    if "$_eden_cc" -c "$_tmp/sdk-target-probe.c" -o "$_target_out" 2>"$_tmp/target-probe.err"; then
        _out_archs=$(lipo -archs "$_target_out" 2>/dev/null || true)
        if [ "$_out_archs" = "x86_64" ]; then
            pass "lipo: EDEN_CC output $_target_out is x86_64 ($_out_archs; not executed)"
        else
            fail "lipo: EDEN_CC output $_target_out is not x86_64 (archs: ${_out_archs:-unknown})"
        fi
    else
        fail "EDEN_CC failed to compile x86_64 probe: $(tr '\n' ' ' < "$_tmp/target-probe.err")"
    fi
    if "$_eden_cxx" -c "$_tmp/sdk-cxx-probe.cpp" -o "$_target_cxx_out" 2>"$_tmp/target-cxx-probe.err"; then
        _out_archs=$(lipo -archs "$_target_cxx_out" 2>/dev/null || true)
        if [ "$_out_archs" = "x86_64" ]; then
            pass "lipo: EDEN_CXX output $_target_cxx_out is x86_64 ($_out_archs; not executed)"
        else
            fail "lipo: EDEN_CXX output $_target_cxx_out is not x86_64 (archs: ${_out_archs:-unknown})"
        fi
    else
        fail "EDEN_CXX failed to compile x86_64 C++ probe: $(tr '\n' ' ' < "$_tmp/target-cxx-probe.err")"
    fi
else
    fail "toolchain-env amd64 initialization failed: $(tr '\n' ' ' < "$_tmp/te-host.err")"
fi

# CMake resolves the arm64-runnable driver and writes wrappers using it.
if [ -f "$NINJA_CACHE" ] && [ -f "$BUILD/ninja-x86_64/tools/cc" ] && [ -f "$BUILD/ninja-x86_64/tools/cxx" ]; then
    _cmake_clang=$(awk -F= '/^EDEN_NATIVE_CLANG:FILEPATH=/{print $2; exit}' "$NINJA_CACHE")
    _cmake_archs=$(lipo -archs "$_cmake_clang" 2>/dev/null || true)
    case " $_cmake_archs " in
        *" arm64 "*|*" arm64e "*)
            if grep -Fq "$_cmake_clang" "$BUILD/ninja-x86_64/tools/cc" && \
               grep -Fq -- "--target=x86_64-apple-darwin" "$BUILD/ninja-x86_64/tools/cc" && \
               grep -Fq "$_cmake_clang" "$BUILD/ninja-x86_64/tools/cxx" && \
               grep -Fq -- "--driver-mode=g++" "$BUILD/ninja-x86_64/tools/cxx" && \
               grep -Fq -- "--target=x86_64-apple-darwin" "$BUILD/ninja-x86_64/tools/cxx"; then
                pass "CMake wrappers use arm64-runnable $_cmake_clang with explicit x86_64 target and g++ driver mode"
            else
                fail "ninja-x86_64/tools/cc or cxx does not use arm64-runnable driver with explicit x86_64 target / g++ mode"
            fi
            ;;
        *)
            fail "CMake EDEN_NATIVE_CLANG='$_cmake_clang' is not arm64-runnable (archs: ${_cmake_archs:-unknown})"
            ;;
    esac
else
    fail "ninja-x86_64 CMake wrappers missing in $BUILD/ninja-x86_64/tools"
fi

_top_host_cc=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$BUILD" -V HOST_CC 2>/dev/null || true)
_top_host_cxx=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$BUILD" -V HOST_CXX 2>/dev/null || true)
_top_ccfb=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$BUILD" -V CC_FOR_BUILD 2>/dev/null || true)
_top_buildcc=$(bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 ROOT_BINARY_DIR="$BUILD" -V BUILD_CC 2>/dev/null || true)
if [ "$_top_host_cc" = "/usr/bin/clang" ] && [ "$_top_host_cxx" = "/usr/bin/clang++" ] && \
   [ "$_top_ccfb" = "/usr/bin/clang" ] && [ "$_top_buildcc" = "/usr/bin/clang" ]; then
    pass "Makefile: HOST_CC/HOST_CXX/CC_FOR_BUILD/BUILD_CC are native /usr/bin/clang(++) even when toolchain exists"
else
    fail "Makefile host compiler variables wrong (HOST_CC='$_top_host_cc' HOST_CXX='$_top_host_cxx' CC_FOR_BUILD='$_top_ccfb' BUILD_CC='$_top_buildcc')"
fi

if grep -q -- '--build=aarch64-apple-darwin --host=x86_64-apple-darwin' "$GATE_ROOT/Frameworks/CoreText/fontconfig/Makefile" && \
   grep -q 'FC_CC_FOR_BUILD := /usr/bin/clang' "$GATE_ROOT/Frameworks/CoreText/fontconfig/Makefile"; then
    pass "fontconfig amd64 configure passes real arm64 build triple and native CC_FOR_BUILD"
else
    fail "fontconfig amd64 configure missing arm64 --build or native CC_FOR_BUILD"
fi
if grep -q -- '--build=aarch64-apple-darwin' "$GATE_ROOT/BSD/lib/ncurses/Makefile" && \
   grep -q -- '--with-build-cc=' "$GATE_ROOT/BSD/lib/ncurses/Makefile"; then
    pass "ncurses amd64 configure passes arm64 --build and native --with-build-cc"
else
    fail "ncurses amd64 Makefile missing arm64 --build or native build compiler"
fi
if grep -q 'ZTARGET=.*x86_64-apple-darwin' "$GATE_ROOT/BSD/usr.bin/zsh/Makefile" && \
   grep -qF -- '--target=${ZTARGET}' "$GATE_ROOT/BSD/usr.bin/zsh/Makefile" && \
   grep -q 'ZTARGET=.*aarch64-apple-darwin' "$GATE_ROOT/BSD/usr.bin/zsh/Makefile" && \
   grep -q -- '--driver-mode=g++' "$GATE_ROOT/cmake/EdenCommon.cmake"; then
    pass "zsh fallback wrapper (explicit ZTARGET x86_64/arm64) and CMake C++ wrapper pin driver mode"
else
    fail "zsh or CMake wrapper missing explicit target/driver-mode settings"
fi

# Verify AppKit linked for x86_64 via lipo + otool + verify-bin.sh.
_appkit_sdk="$AMD64_SDK/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
_appkit_sysroot="$BUILD/sysroot-amd64/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
if [ -f "$_appkit_sdk" ] && [ -f "$_appkit_sysroot" ]; then
    _ak_archs=$(lipo -archs "$_appkit_sysroot" 2>/dev/null || true)
    _ak_hdr=$(otool -hv "$_appkit_sysroot" 2>/dev/null || true)
    _ak_sdk_archs=$(lipo -archs "$_appkit_sdk" 2>/dev/null || true)
    if [ "$_ak_archs" = "x86_64" ] && [ "$_ak_sdk_archs" = "x86_64" ] && printf '%s\n' "$_ak_hdr" | grep -q 'X86_64'; then
        pass "lipo/otool: AppKit linked for x86_64 in EdenOS-amd64.sdk and sysroot-amd64"
    else
        fail "AppKit arch mismatch (sysroot=$_ak_archs, sdk=$_ak_sdk_archs)"
    fi
    if otool -L "$_appkit_sysroot" >/dev/null 2>&1; then
        pass "otool -L: AppKit Mach-O load commands valid"
    else
        fail "otool -L failed on $_appkit_sysroot"
    fi
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$_appkit_sysroot"; then
        pass "verify-bin.sh amd64 PASS on AppKit (0 leaks, 0 AVX)"
    else
        fail "verify-bin.sh amd64 FAILED on AppKit"
    fi
else
    fail "AppKit binary missing in EdenOS-amd64.sdk or sysroot-amd64"
fi

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
[ "$FAILS" -eq 0 ]
