#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -x "$cand/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/ar" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C30-build: SKIP no build tree with arm64 toolchain" >&2; exit 2; }
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BASE/sysroot-C30
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/../coord
OBJ=$BASE/out/arm64-obj-C30
OUT=$ROOT/out/C30
mkdir -p "$OUT/host"
cd "$ROOT" || exit 1
[ -d "$SDK" ] || { echo "C30-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C30-build: SKIP toolchain clang missing" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "C30-build: SKIP no sysroot at $SYSROOT" >&2; exit 2; }
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C30-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C30 %s C30-build\n' "$$" > "$COORD/buildlock/owner"
mkdir -p "$OBJ/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJ/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJ/tools/clang++-arm64"
chmod +x "$OBJ/tools/clang-arm64" "$OBJ/tools/clang++-arm64"
export CC="$OBJ/tools/clang-arm64" CXX="$OBJ/tools/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJ"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
unset MACOSX_DEPLOYMENT_TARGET
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$OBJ RAVYN_SDKROOT=$SDK"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
echo "C30-build: libcompiler_rt (arm64) -> sysroot-C30 + SDK"
bmake -C "$ROOT/Libraries/Libsystem/libcompiler_rt" "$@" -j2 all
[ -f "$SYSROOT/usr/lib/system/libcompiler_rt.dylib" ] || { echo "C30-build: FAIL libcompiler_rt.dylib not staged" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin"
xcrun clang -arch arm64 -O1 -Wall -mmacosx-version-min=26.0 -o "$SYSROOT/usr/local/bin/C30-rtprobe" "$ROOT/tools/tests/C30-rtprobe.c"
xcrun clang -arch arm64 -O1 -Wall -mmacosx-version-min=26.0 -o "$OUT/host/C30-rtprobe" "$ROOT/tools/tests/C30-rtprobe.c"
xcrun clang -arch arm64 -O1 -Wall -mmacosx-version-min=26.0 -o "$SYSROOT/usr/local/bin/C30-diag" "$ROOT/tools/tests/C30-diag.c"
xcrun clang -arch arm64 -O1 -Wall -mmacosx-version-min=26.0 -o "$OUT/host/C30-diag" "$ROOT/tools/tests/C30-diag.c"
"$OUT/host/C30-rtprobe" > "$ROOT/tools/tests/C30-probe.host.txt"
grep -q '^C30-PROBE-DONE fails=0$' "$ROOT/tools/tests/C30-probe.host.txt" || { echo "C30-build: FAIL host probe" >&2; exit 1; }
"$OUT/host/C30-diag" > "$OUT/C30-diag.host.txt" 2>&1 || true
nm -gU "$SYSROOT/usr/lib/system/libcompiler_rt.dylib" | awk '{print $NF}' | sort > "$OUT/ours-exports.txt"
dyld_info -exports /usr/lib/system/libcompiler_rt.dylib 2>/dev/null | awk 'NR>2 && $1 ~ /^0x/ {print $2}' | sort > "$OUT/host-exports.txt"
_missing=$(comm -23 "$OUT/host-exports.txt" "$OUT/ours-exports.txt" | wc -l | tr -d ' ')
[ "$_missing" = 0 ] || { echo "C30-build: FAIL $_missing host exports missing" >&2; comm -23 "$OUT/host-exports.txt" "$OUT/ours-exports.txt" >&2; exit 1; }
echo "C30-build: PASS dylib=$(shasum -a 256 "$SYSROOT/usr/lib/system/libcompiler_rt.dylib" | cut -c1-12) probe=$(shasum -a 256 "$SYSROOT/usr/local/bin/C30-rtprobe" | cut -c1-12) host_exports=$(wc -l < "$OUT/host-exports.txt" | tr -d ' ') ours_exports=$(wc -l < "$OUT/ours-exports.txt" | tr -d ' ')"
