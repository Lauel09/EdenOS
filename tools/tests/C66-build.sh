#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../../build/Developer" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C66"
export SYSROOT_DIR="$BASE/sysroot-C66"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$BASE/../out/C66/host"
TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64" "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
export CXX="$MAKEOBJDIRPREFIX/tools/clang++-arm64"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT_DIR MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export SYSROOT_DIR="$BASE/sysroot-C66"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C66"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C66-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C66 %s C66-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$BASE/../out/C66/host/C66probe" "$ROOT/tools/tests/C66-probe.c"
timeout 120 "$BASE/../out/C66/host/C66probe" > "$BASE/../out/C66/host/run1.txt" 2>/dev/null
timeout 120 "$BASE/../out/C66/host/C66probe" > "$BASE/../out/C66/host/run2.txt" 2>/dev/null
if ! diff -q "$BASE/../out/C66/host/run1.txt" "$BASE/../out/C66/host/run2.txt" >/dev/null; then
    echo "C66-build: FAIL nondeterministic host output"
    diff "$BASE/../out/C66/host/run1.txt" "$BASE/../out/C66/host/run2.txt" | head -20
    exit 1
fi
grep -q '^c66.end=1$' "$BASE/../out/C66/host/run1.txt" || {
    echo "C66-build: FAIL host run did not reach c66.end"
    tail -5 "$BASE/../out/C66/host/run1.txt"
    exit 1
}
if ! diff -q "$ROOT/tools/tests/C66-probe.host.txt" "$BASE/../out/C66/host/run1.txt" >/dev/null; then
    echo "C66-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C66-probe.host.txt" "$BASE/../out/C66/host/run1.txt" | head -20
    exit 1
fi
timeout 120 "$BASE/../out/C66/host/C66probe" --check "$ROOT/tools/tests/C66-probe.host.txt" "$ROOT/tools/tests/C66-probe.variants.txt" > "$BASE/../out/C66/host/selfcheck.txt" 2>/dev/null
grep -q '^C66-CHECK PASS' "$BASE/../out/C66/host/selfcheck.txt" || {
    echo "C66-build: FAIL host self-check"
    tail -20 "$BASE/../out/C66/host/selfcheck.txt"
    exit 1
}
echo "C66-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C66-probe.host.txt" | tr -d ' ') lines)"

rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
mkdir -p "$SYSROOT_DIR/usr/lib/system"

build_lib() {
    dirname=$1; libname=$2; curver=$3; compat=$4; shift 4
    T="$ROOT/Libraries/Libsystem/$dirname"
    cd "$T"
    env -u SUBDIR bmake $BM_ARGS "$@" >/dev/null
    OBJ_T=$(env -u SUBDIR bmake $BM_ARGS -V .OBJDIR)
    rm -f "$OBJ_T/lib${libname}.a"
    ar -r "$OBJ_T/lib${libname}.a" $(for o in "$@"; do echo "$OBJ_T/$o"; done)
    "$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_T/lib${libname}.dylib" \
      -Wl,-force_load,"$OBJ_T/lib${libname}.a" \
      --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
      -Wl,-install_name,/usr/lib/system/lib${libname}.dylib \
      -Wl,-current_version,$curver -Wl,-compatibility_version,$compat \
      -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" \
      -umbrella System -Wl,-upward-lobjc -lsystem_c -lsystem_platform -ldispatch -ldyld
    cp -f "$OBJ_T/lib${libname}.dylib" "$SYSROOT_DIR/usr/lib/system/lib${libname}.dylib"
    echo "built lib${libname}.dylib"
}

build_lib libunc unc 31 1.0.0 impl.o
build_lib libkeymgr keymgr 31 1.0.0 impl.o
build_lib libkxld kxld 1.0 1.0.0 impl.o
build_lib libcorecrypto corecrypto 1922.0.25 1.0.0 impl.o
build_lib libcorecrypto_noasm corecrypto_noasm 1922.0.25 1.0.0 impl.o
build_lib libcorecrypto_trace corecrypto_trace 1922.0.25 1.0.0 impl.o
build_lib libsystem_darwindirectory system_darwindirectory 1.0 1.0.0 impl.o
build_lib libsystem_sanitizers system_sanitizers 1.0 1.0.0 impl.o
build_lib libsystem_trial system_trial 474 1.0.0 impl.o
build_lib libsystem_oslog system_oslog 1.0 1.0.0 stubs.o
build_lib libsystem_sysctl system_sysctl 1.0 1.0.0 stubs.o
build_lib libsystem_util system_util 1.0 1.0.0 stubs.o
build_lib libsystem_voucher system_voucher 1.0 1.0.0 stubs.o
build_lib libsystem_telemetry system_telemetry 1.0 1.0.0 stubs.o
build_lib libsystem_trust system_trust 1.0 1.0.0 stubs.o

mkdir -p "$SYSROOT_DIR/usr/local/share/C66" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C66/C66probe" "$ROOT/tools/tests/C66-probe.c"
cp -f "$ROOT/tools/tests/C66-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C66/C66-golden.txt"
cp -f "$ROOT/tools/tests/C66-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C66/C66-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C66-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C66/C66probe --check /usr/local/share/C66/C66-golden.txt /usr/local/share/C66/C66-variants.txt > /tmp/c66.out 2>&1
cat /tmp/c66.out
if grep -q "^C66-CHECK PASS" /tmp/c66.out; then
  echo "C66-GATE PASS"
else
  echo "C66-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C66-gate"
for f in usr/lib/system/libunc.dylib usr/lib/system/libkeymgr.dylib usr/lib/system/libkxld.dylib usr/lib/system/libcorecrypto.dylib usr/lib/system/libcorecrypto_noasm.dylib usr/lib/system/libcorecrypto_trace.dylib usr/lib/system/libsystem_darwindirectory.dylib usr/lib/system/libsystem_sanitizers.dylib usr/lib/system/libsystem_trial.dylib usr/lib/system/libsystem_oslog.dylib usr/lib/system/libsystem_sysctl.dylib usr/lib/system/libsystem_util.dylib usr/lib/system/libsystem_voucher.dylib usr/lib/system/libsystem_telemetry.dylib usr/lib/system/libsystem_trust.dylib usr/local/share/C66/C66probe usr/local/share/C66/C66-golden.txt usr/local/share/C66/C66-variants.txt usr/local/bin/C66-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
{
  for f in libunc libkeymgr libkxld libcorecrypto libcorecrypto_noasm libcorecrypto_trace libsystem_darwindirectory libsystem_sanitizers libsystem_trial libsystem_oslog libsystem_sysctl libsystem_util libsystem_voucher libsystem_telemetry libsystem_trust; do
    printf '%s ours_exports=%s install_name=%s\n' "$f" "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/$f.dylib" 2>/dev/null | wc -l | tr -d ' ')" "$(otool -D "$SYSROOT_DIR/usr/lib/system/$f.dylib" | tail -1)"
  done
} > "$BASE/../out/C66/exports-check.txt" 2>&1 || true
cat "$BASE/../out/C66/exports-check.txt"
echo "C66-build: PASS"
