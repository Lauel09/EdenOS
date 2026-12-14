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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C71"
export SYSROOT_DIR="$BASE/sysroot-C71"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$BASE/../out/C71/host" "$SYSROOT_DIR/usr/lib/system" "$SYSROOT_DIR/usr/local/share/C71" "$SYSROOT_DIR/usr/local/bin"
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
export SYSROOT_DIR="$BASE/sysroot-C71"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C71"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$BASE/../out/C71/host/C71probe" "$ROOT/tools/tests/C71-probe.c" -ldl
timeout 300 "$BASE/../out/C71/host/C71probe" > "$BASE/../out/C71/host/run1.txt" 2>/dev/null
timeout 300 "$BASE/../out/C71/host/C71probe" > "$BASE/../out/C71/host/run2.txt" 2>/dev/null
if ! diff -q "$BASE/../out/C71/host/run1.txt" "$BASE/../out/C71/host/run2.txt" >/dev/null; then
    echo "C71-build: FAIL nondeterministic host output" >&2
    diff "$BASE/../out/C71/host/run1.txt" "$BASE/../out/C71/host/run2.txt" | head -20
    exit 1
fi
if ! diff -q "$ROOT/tools/tests/C71-probe.host.txt" "$BASE/../out/C71/host/run1.txt" >/dev/null; then
    echo "C71-build: FAIL host output differs from golden" >&2
    diff "$ROOT/tools/tests/C71-probe.host.txt" "$BASE/../out/C71/host/run1.txt" | head -20
    exit 1
fi
echo "C71-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C71-probe.host.txt" | tr -d ' ') lines)"
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C71-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C71 %s C71-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
cd "$ROOT/Libraries/Libsystem/CommonCrypto"
env -u SUBDIR bmake $BM_ARGS -j2
cd "$ROOT"
test -f "$SYSROOT_DIR/usr/lib/system/libcommonCrypto.dylib"
echo "C71-build: libcommonCrypto built"
trap - EXIT
rm -rf "$LOCK"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C71/C71probe" "$ROOT/tools/tests/C71-probe.c" -ldl
cp -f "$ROOT/tools/tests/C71-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C71/C71-golden.txt"
printf '#!/bin/sh\n/usr/local/share/C71/C71probe --check /usr/local/share/C71/C71-golden.txt > /tmp/c71.out 2>&1\ncat /tmp/c71.out\nif grep -q "^C71-CHECK PASS" /tmp/c71.out; then\n  echo "C71-GATE PASS"\nelse\n  echo "C71-GATE FAIL"\nfi\n' > "$SYSROOT_DIR/usr/local/bin/C71-gate"
chmod +x "$SYSROOT_DIR/usr/local/bin/C71-gate"
for f in usr/lib/system/libcommonCrypto.dylib usr/local/share/C71/C71probe usr/local/share/C71/C71-golden.txt usr/local/bin/C71-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
nm -gU "$SYSROOT_DIR/usr/lib/system/libcommonCrypto.dylib" > "$BASE/../out/C71/exports.txt" 2>&1 || true
echo "C71-build: PASS"
