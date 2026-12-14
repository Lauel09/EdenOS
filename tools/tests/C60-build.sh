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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C60"
export SYSROOT_DIR="$BASE/sysroot-C60"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$BASE/../out/C60/host"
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
export SYSROOT_DIR="$BASE/sysroot-C60"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C60"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C60-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C60 %s C60-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$BASE/../out/C60/host/C60probe" "$ROOT/tools/tests/C60-probe.c"
timeout 120 "$BASE/../out/C60/host/C60probe" > "$BASE/../out/C60/host/run1.txt" 2>/dev/null
timeout 120 "$BASE/../out/C60/host/C60probe" > "$BASE/../out/C60/host/run2.txt" 2>/dev/null
if ! diff -q "$BASE/../out/C60/host/run1.txt" "$BASE/../out/C60/host/run2.txt" >/dev/null; then
    echo "C60-build: FAIL nondeterministic host output"
    diff "$BASE/../out/C60/host/run1.txt" "$BASE/../out/C60/host/run2.txt" | head -20
    exit 1
fi
grep -q '^c60.end=1$' "$BASE/../out/C60/host/run1.txt" || {
    echo "C60-build: FAIL host run did not reach c60.end"
    tail -5 "$BASE/../out/C60/host/run1.txt"
    exit 1
}
if ! diff -q "$ROOT/tools/tests/C60-probe.host.txt" "$BASE/../out/C60/host/run1.txt" >/dev/null; then
    echo "C60-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C60-probe.host.txt" "$BASE/../out/C60/host/run1.txt" | head -20
    exit 1
fi
timeout 120 "$BASE/../out/C60/host/C60probe" --check "$ROOT/tools/tests/C60-probe.host.txt" "$ROOT/tools/tests/C60-probe.variants.txt" > "$BASE/../out/C60/host/selfcheck.txt" 2>/dev/null
grep -q '^C60-CHECK PASS' "$BASE/../out/C60/host/selfcheck.txt" || {
    echo "C60-build: FAIL host self-check"
    tail -20 "$BASE/../out/C60/host/selfcheck.txt"
    exit 1
}
echo "C60-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C60-probe.host.txt" | tr -d ' ') lines)"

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

build_lib libsystem_sandbox system_sandbox 2680.0.50 1 sandbox.o d7_rootless.o d7_sandbox_data.o c60_sandbox.o
build_lib libquarantine quarantine 196.0.1 1 quarantine.o c60_responsibility.o
build_lib libsystem_eligibility system_eligibility 289.80.56 1.0.0 stubs.o
build_lib libsystem_symptoms system_symptoms 1.0 1.0.0 stubs.o
build_lib libsystem_secinit system_secinit 168.40.2 1.0.0 stubs.o
build_lib libsystem_telemetry system_telemetry 1.0 1.0.0 stubs.o
build_lib libsystem_oslog system_oslog 1.0 1.0.0 stubs.o
build_lib libsystem_sysctl system_sysctl 1.0 1.0.0 stubs.o
build_lib libsystem_trust system_trust 1.0 1.0.0 stubs.o
build_lib libsystem_util system_util 1.0 1.0.0 stubs.o
build_lib libsystem_voucher system_voucher 1.0 1.0.0 stubs.o

mkdir -p "$SYSROOT_DIR/usr/local/share/C60" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C60/C60probe" "$ROOT/tools/tests/C60-probe.c"
cp -f "$ROOT/tools/tests/C60-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C60/C60-golden.txt"
cp -f "$ROOT/tools/tests/C60-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C60/C60-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C60-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C60/C60probe --check /usr/local/share/C60/C60-golden.txt /usr/local/share/C60/C60-variants.txt > /tmp/c60.out 2>&1
cat /tmp/c60.out
if grep -q "^C60-CHECK PASS" /tmp/c60.out; then
  echo "C60-GATE PASS"
else
  echo "C60-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C60-gate"
for f in usr/lib/system/libsystem_sandbox.dylib usr/lib/system/libquarantine.dylib usr/lib/system/libsystem_eligibility.dylib usr/lib/system/libsystem_symptoms.dylib usr/lib/system/libsystem_secinit.dylib usr/lib/system/libsystem_telemetry.dylib usr/lib/system/libsystem_oslog.dylib usr/lib/system/libsystem_sysctl.dylib usr/lib/system/libsystem_trust.dylib usr/lib/system/libsystem_util.dylib usr/lib/system/libsystem_voucher.dylib usr/local/share/C60/C60probe usr/local/share/C60/C60-golden.txt usr/local/share/C60/C60-variants.txt usr/local/bin/C60-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
{
  echo "host sandbox=$(wc -l < "$BASE/../out/C60/libsystem_sandbox.dyldinfo.syms" | tr -d ' ') quarantine=$(wc -l < "$BASE/../out/C60/libquarantine.dyldinfo.syms" | tr -d ' ')"
  for f in libsystem_sandbox libquarantine libsystem_eligibility libsystem_symptoms libsystem_secinit; do
    printf '%s ours=%s\n' "$f" "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/$f.dylib" | awk '{print $NF}' | sort -u | wc -l | tr -d ' ')"
    nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/$f.dylib" | awk '{print $NF}' | LC_ALL=C sort -u > "$BASE/../out/C60/$f.ours2.syms"
    LC_ALL=C sort -u "$BASE/../out/C60/$f.dyldinfo.syms" > "$BASE/../out/C60/$f.host.sorted"
    comm -23 "$BASE/../out/C60/$f.host.sorted" "$BASE/../out/C60/$f.ours2.syms" | sed "s/^/$f MISSING /"
    comm -13 "$BASE/../out/C60/$f.host.sorted" "$BASE/../out/C60/$f.ours2.syms" | sed "s/^/$f EXTRA /"
  done
} > "$BASE/../out/C60/exports-check.txt" 2>&1 || true
cat "$BASE/../out/C60/exports-check.txt"
echo "C60-build: PASS"
