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
LANE=${C312_LANE:-C312}
OUT=${C312_OUT:-$ROOT/../../out/$LANE}
SYSROOT=${C312_SYSROOT:-${BASE:-$ROOT/../../build}/sysroot-$LANE}
COORD=${C312_COORD:-$ROOT/../../coord}
PROBE=infoprobe
CFLAGS="-O1 -D_DARWIN_C_SOURCE -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign -Wl,-export_dynamic"
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

make_shim()
{
	mkdir -p "$OUT/shim/os"
	{
		sed 's/__OS_LOG_H__/__C312_OS_LOG_SHIM_H__/g' \
			"$(xcrun --show-sdk-path)/usr/include/os/log.h"
		cat <<'EOF'

#undef os_log_create
#undef os_log_info_enabled
#undef os_log_debug_enabled
EOF
	} > "$OUT/shim/os/log.h"
	git -C "$ROOT" show HEAD:BSD/usr.sbin/mDNSResponder/mDNSShared/dns_sd.h \
		> "$OUT/shim/dns_sd.h"
	git -C "$ROOT" show HEAD:BSD/usr.sbin/configd/dnsinfo/dnsinfo.h \
		> "$OUT/shim/dnsinfo.h"
}

build_probes()
{
	make_shim
	xcrun clang $CFLAGS -I"$OUT/shim" -o "$OUT/host/$LANE-$PROBE" "tools/tests/$LANE-$PROBE.c" -lresolv
	xcrun clang $CFLAGS -I"$OUT/shim" -arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/$LANE-$PROBE" "tools/tests/$LANE-$PROBE.c" -lresolv
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C312-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf '%s %s %s-build\n' "$LANE" "$$" "$LANE" > "$COORD/buildlock/owner"
}

need_base()
{
	[ -n "$BASE" ] || { echo "C312-build: SKIP no build tree" >&2; exit 2; }
}

build_lib()
{
	need_base
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-$LANE"
	export SYSROOT_DIR="$SYSROOT"
	export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
	export MAKESYSPATH="$ROOT/BSD/share/mk"
	make_shim
	mkdir -p "$MAKEOBJDIRPREFIX/tools"
	TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin -I"%s/shim" "$@"\n' "$TC" "$OUT" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
	export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
	VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
	BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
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
	(cd "Libraries/Libsystem/libresolv" && env -u SUBDIR bmake -j${C312_JOBS:-4} $BM_ARGS)
	shasum -a 256 "$SYSROOT/usr/lib/libresolv.9.dylib"
}

host_lib_run()
{
	build_probes
	[ -f "$SYSROOT/usr/lib/libresolv.9.dylib" ] || { echo "C312-build: SKIP no $SYSROOT/usr/lib/libresolv.9.dylib" >&2; exit 2; }
	rm -rf "$OUT/libiso"
	mkdir -p "$OUT/libiso"
	cp -f "$SYSROOT/usr/lib/libresolv.9.dylib" "$OUT/libiso/"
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
		echo "C312-build: FAIL host output not deterministic" >&2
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
	host_lib_run --check "tools/tests/$LANE-$PROBE.host.txt"
	;;
--libs)
	build_lib
	;;
--stage)
	build_probes
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/$LANE"
	cp -f "$OUT/guest/$LANE-$PROBE" "$SYSROOT/usr/local/bin/$LANE-$PROBE"
	cp -f "tools/tests/$LANE-$PROBE.host.txt" "$SYSROOT/usr/local/share/$LANE/$LANE-$PROBE.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/$LANE-$PROBE" \
		"$SYSROOT/usr/local/share/$LANE/$LANE-$PROBE.host.txt"
	if [ -f "$SYSROOT/usr/lib/libresolv.9.dylib" ]; then
		shasum -a 256 "$SYSROOT/usr/lib/libresolv.9.dylib"
	fi
	;;
esac
echo "C312-build: PASS"
