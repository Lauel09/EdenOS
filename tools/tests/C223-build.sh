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
[ -n "$BASE" ] || { echo "C223-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C223
COORD=$BASE/../coord
OUT=${C223_OUT:-$BASE/../out/C223}
PROBES="${C223_PROBES:-survey}"
LIBS="-liconv -lutil"
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-fno-builtin -fstack-protector-all \
			-o "$OUT/host/C223-$p" "tools/tests/C223-$p.c" $LIBS
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-fno-builtin -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C223-$p" "tools/tests/C223-$p.c" $LIBS
	done
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C223-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C223 %s C223-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C223-$p" > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		"$OUT/host/C223-$p" > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C223-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -20 >&2
			exit 1
		}
		cp -f "$OUT/$p.g1.txt" "tools/tests/C223-$p.host.txt"
		shasum -a 256 "tools/tests/C223-$p.host.txt"
	done
	;;
--check-host)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C223-$p" --check "tools/tests/C223-$p.host.txt" < /dev/null
	done
	;;
--stage)
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C223"
		cp -f "$OUT/guest/C223-$p" "$SYSROOT/usr/local/bin/C223-$p"
		cp -f "tools/tests/C223-$p.host.txt" "$SYSROOT/usr/local/share/C223/C223-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C223-$p" \
			"$SYSROOT/usr/local/share/C223/C223-$p.host.txt"
	done
	;;
--libs|--info|--asl)
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C223"
	export SYSROOT_DIR="$SYSROOT"
	export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
	export MAKESYSPATH="$ROOT/BSD/share/mk"
	mkdir -p "$MAKEOBJDIRPREFIX/tools"
	TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
	CLANG="$TC/usr/bin/clang"
	[ -x "$CLANG" ] || CLANG=$(command -v clang)
	MAIN=$(git worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
	FALLBACK=
	for d in Kernel/xnu/bsd Kernel/xnu/libsyscall/mach Kernel/xnu/libkern \
	    Kernel/xnu/EXTERNAL_HEADERS Kernel/xnu/libsyscall/wrappers/spawn \
	    BSD/include/apple; do
		[ -d "$MAIN/$d" ] && FALLBACK="$FALLBACK -I$MAIN/$d"
	done
	mkdir -p "$OUT/shadow"
	rm -f "$OUT/shadow"/*.h
	printf '#include "%s/usr/include/spawn.h"\n' "$RAVYN_SDKROOT" > "$OUT/shadow/spawn.h"
	for hd in BSD/usr.sbin/mDNSResponder/mDNSShared BSD/usr.sbin/configd/dnsinfo; do
		[ -d "$MAIN/$hd" ] && cp -f "$MAIN/$hd"/*.h "$OUT/shadow/" 2>/dev/null || true
	done
	if [ "${1:-}" = "--info" ] || [ "${1:-}" = "--asl" ]; then
		printf '#include_next <Availability.h>\n#undef API_AVAILABLE\n#define API_AVAILABLE(...)\n#undef API_UNAVAILABLE\n#define API_UNAVAILABLE(...)\n' > "$OUT/shadow/Availability.h"
		mkdir -p "$OUT/shadow/os"
		printf '#include_next <os/availability.h>
#undef API_AVAILABLE
#define API_AVAILABLE(...)
#undef API_UNAVAILABLE
#define API_UNAVAILABLE(...)
' > "$OUT/shadow/os/availability.h"
	fi
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin -I"%s/shadow" -Wno-implicit-function-declaration "$@"%s\n' \
	    "$CLANG" "$OUT" "$FALLBACK" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
	VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
	BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
	[ -d "$ROOT/Developer/ravynOS.sdk" ] || \
	    BM_ARGS="$BM_ARGS SDK_SOURCE_DIR=$MAIN/Developer/ravynOS.sdk"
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
	lock
	LIBDIR=Libraries/Libsystem/libsystem_c
	LIBNAME=libsystem_c
	if [ "${1:-}" = "--info" ]; then
		LIBDIR=Libraries/Libsystem/libsystem_info
		LIBNAME=libsystem_info
	elif [ "${1:-}" = "--asl" ]; then
		LIBDIR=Libraries/Libsystem/libsystem_asl
		LIBNAME=libsystem_asl
	fi
	if [ "${1:-}" = "--info" ]; then
		printf 'int atomic_fetch_add(int*p,int v){return __atomic_fetch_add(p,v,__ATOMIC_SEQ_CST);}\nint atomic_fetch_sub(int*p,int v){return __atomic_fetch_sub(p,v,__ATOMIC_SEQ_CST);}\nunsigned int atomic_fetch_or(unsigned int*p,unsigned int v){return __atomic_fetch_or(p,v,__ATOMIC_SEQ_CST);}\n' > "$OUT/atomic-shim.c"
		xcrun clang -arch arm64 -O2 -c "$OUT/atomic-shim.c" -o "$OUT/atomic-shim.o"
		DEF_LDFLAGS=$(cd "$LIBDIR" && env -u SUBDIR bmake $BM_ARGS -V LDFLAGS 2>/dev/null)
		(cd "$LIBDIR" && env -u SUBDIR bmake -j${C223_JOBS:-4} $BM_ARGS "LDFLAGS=$DEF_LDFLAGS $OUT/atomic-shim.o")
	else
		(cd "$LIBDIR" && env -u SUBDIR bmake -j${C223_JOBS:-4} $BM_ARGS)
	fi
	shasum -a 256 "$SYSROOT/usr/lib/system/$LIBNAME.dylib"
	;;
esac
echo "C223-build: PASS"
