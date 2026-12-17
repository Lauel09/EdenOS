#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
	if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
		BASE=$(CDPATH= cd -- "$cand" && pwd -P)
		break
	fi
done
[ -n "$BASE" ] || { echo "C311-build: SKIP no build tree" >&2; exit 2; }
LANE=${C311_LANE:-C311}
SYSROOT=${C311_SYSROOT:-$BASE/sysroot-$LANE}
COORD=${C311_COORD:-$BASE/../coord}
OUT=${C311_OUT:-$BASE/../out/$LANE}
RAVYN_SDK=${RAVYN_SDKROOT:-$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
PROBE=infoprobe
CFLAGS="-O1 -D_DARWIN_C_SOURCE -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign"
HOSTSDK=$(xcrun --show-sdk-path)
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
	xcrun clang $CFLAGS -o "$OUT/host/$LANE-$PROBE" "tools/tests/$LANE-$PROBE.c" \
		-L"$HOSTSDK/usr/lib/system" -lsystem_info -lresolv
	xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 -isysroot "$RAVYN_SDK" -I"$RAVYN_SDK/usr/include/arpa" \
		-o "$OUT/guest/$LANE-$PROBE" "tools/tests/$LANE-$PROBE.c" \
		-L"$RAVYN_SDK/usr/lib/system" -lsystem_info -L"$RAVYN_SDK/usr/lib" -lresolv
}

clone_sysroot()
{
	[ -d "$SYSROOT" ] && return 0
	(
		lock
		cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT"
	)
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C311-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf '%s %s %s-build\n' "$LANE" "$$" "$LANE" > "$COORD/buildlock/owner"
}

make_shim()
{
	mkdir -p "$OUT/shim/os"
	cat > "$OUT/shim/os/log.h" <<'EOF'
#ifndef __C311_OS_LOG_SHIM_H__
#define __C311_OS_LOG_SHIM_H__
#include <os/base.h>
#include <Availability.h>
#include <stdbool.h>
#include <os/object.h>
typedef struct os_log_s *os_log_t;
typedef uint32_t os_log_type_t;
#include_next <os/log.h>
#define OS_LOG_TYPE_DEFAULT 0x00
#define OS_LOG_TYPE_INFO 0x01
#define OS_LOG_TYPE_DEBUG 0x02
#define OS_LOG_TYPE_ERROR 0x10
#define OS_LOG_TYPE_FAULT 0x11
extern struct os_log_s _os_log_default;
#define OS_LOG_DEFAULT ((os_log_t)&_os_log_default)
#define os_log(...) ((void)0)
#define os_log_info(...) ((void)0)
#define os_log_debug(...) ((void)0)
#define os_log_error(...) ((void)0)
#define os_log_fault(...) ((void)0)
#endif
EOF
}

build_lib()
{
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-$LANE"
	export SYSROOT_DIR="$SYSROOT"
	export RAVYN_SDKROOT="$RAVYN_SDK"
	export MAKESYSPATH="$ROOT/BSD/share/mk"
	make_shim
	mkdir -p "$MAKEOBJDIRPREFIX/tools"
	TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin -isystem "%s/shim" "$@"\n' "$TC" "$OUT" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
	VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
	BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDK"
	export SUBDIR=""
	for v in $VARS; do
		val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
		[ -n "$val" ] && export "$v=$val"
	done
	export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
	export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
	export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
	export SHLIB_FULLVERSION=
	unset MACOSX_DEPLOYMENT_TARGET
	printf 'int atomic_fetch_add(int*p,int v){return __atomic_fetch_add(p,v,__ATOMIC_SEQ_CST);}\nint atomic_fetch_sub(int*p,int v){return __atomic_fetch_sub(p,v,__ATOMIC_SEQ_CST);}\nunsigned int atomic_fetch_or(unsigned int*p,unsigned int v){return __atomic_fetch_or(p,v,__ATOMIC_SEQ_CST);}\n' > "$OUT/atomic-shim.c"
	$CC -O2 -c "$OUT/atomic-shim.c" -o "$OUT/atomic-shim.o"
	DEF_LDFLAGS=$(cd "Libraries/Libsystem/libsystem_info" && env -u SUBDIR bmake $BM_ARGS -V LDFLAGS 2>/dev/null)
	lock
	(cd "Libraries/Libsystem/libsystem_info" && env -u SUBDIR bmake -j${C311_JOBS:-4} $BM_ARGS "LDFLAGS=$DEF_LDFLAGS $OUT/atomic-shim.o")
	shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_info.dylib"
}

host_lib_run()
{
	rm -rf "$OUT/libiso"
	mkdir -p "$OUT/libiso"
	cp -f "$SYSROOT/usr/lib/system/libsystem_info.dylib" "$OUT/libiso/"
	DYLD_LIBRARY_PATH="$OUT/libiso" "$OUT/host/$LANE-$PROBE" "$@" < /dev/null
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	"$OUT/host/$LANE-$PROBE" 2>/dev/null < /dev/null > "$OUT/$PROBE.g1.txt"
	"$OUT/host/$LANE-$PROBE" 2>/dev/null < /dev/null > "$OUT/$PROBE.g2.txt"
	diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" >/dev/null || {
		echo "C311-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/$PROBE.g1.txt" "tools/tests/$LANE-$PROBE.host.txt"
	shasum -a 256 "tools/tests/$LANE-$PROBE.host.txt"
	;;
--check-host)
	build_probes
	"$OUT/host/$LANE-$PROBE" --check "tools/tests/$LANE-$PROBE.host.txt" < /dev/null
	;;
--check-lib)
	build_probes
	host_lib_run --check "tools/tests/$LANE-$PROBE.host.txt"
	;;
--hybrid)
	shift
	build_probes
	host_lib_run --only "${1:-}" 2>&1
	;;
--libs)
	clone_sysroot
	build_lib
	;;
--stage)
	build_probes
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/$LANE"
	cp -f "$OUT/guest/$LANE-$PROBE" "$SYSROOT/usr/local/bin/$LANE-$PROBE"
	cp -f "tools/tests/$LANE-$PROBE.host.txt" "$SYSROOT/usr/local/share/$LANE/$LANE-$PROBE.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/$LANE-$PROBE" \
		"$SYSROOT/usr/local/share/$LANE/$LANE-$PROBE.host.txt" \
		"$SYSROOT/usr/lib/system/libsystem_info.dylib"
	;;
esac
echo "C311-build: PASS"
