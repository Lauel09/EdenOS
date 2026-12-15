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
[ -n "$BASE" ] || { echo "C121-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C121
COORD=$BASE/../coord
OUT=${C121_OUT:-$ROOT/out/C121}
PROBE=infoprobe
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-o "$OUT/host/C121-$PROBE" "tools/tests/C121-$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C121-$PROBE" "tools/tests/C121-$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C56-probe" "tools/tests/C56-probe.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C50-probe" "tools/tests/C50-probe.c"
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C121-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C121 %s C121-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	"$OUT/host/C121-$PROBE" 2>/dev/null < /dev/null | grep -v '^\[end\] lines=' > "$OUT/$PROBE.g1.txt"
	"$OUT/host/C121-$PROBE" 2>/dev/null < /dev/null | grep -v '^\[end\] lines=' > "$OUT/$PROBE.g2.txt"
	diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" >/dev/null || {
		echo "C121-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/$PROBE.g1.txt" "tools/tests/C121-$PROBE.host.txt"
	shasum -a 256 "tools/tests/C121-$PROBE.host.txt"
	;;
--check-host)
	build_probes
	"$OUT/host/C121-$PROBE" --check "tools/tests/C121-$PROBE.host.txt" < /dev/null
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C121" \
		"$SYSROOT/usr/local/share/C56" "$SYSROOT/usr/local/share/C50"
	cp -f "$OUT/guest/C121-$PROBE" "$SYSROOT/usr/local/bin/C121-$PROBE"
	cp -f "tools/tests/C121-$PROBE.host.txt" "$SYSROOT/usr/local/share/C121/C121-$PROBE.host.txt"
	cp -f "$OUT/guest/C56-probe" "$SYSROOT/usr/local/bin/C56-probe"
	cp -f "tools/tests/C56-probe.host.txt" "$SYSROOT/usr/local/share/C56/C56-probe.host.txt"
	cp -f "$OUT/guest/C50-probe" "$SYSROOT/usr/local/bin/C50-probe"
	cp -f "tools/tests/C50-probe.host.txt" "$SYSROOT/usr/local/share/C50/C50-probe.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/C121-$PROBE" \
		"$SYSROOT/usr/local/share/C121/C121-$PROBE.host.txt" \
		"$SYSROOT/usr/local/bin/C56-probe" \
		"$SYSROOT/usr/local/share/C56/C56-probe.host.txt" \
		"$SYSROOT/usr/local/bin/C50-probe" \
		"$SYSROOT/usr/local/share/C50/C50-probe.host.txt"
	;;
--libs)
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C121"
	export SYSROOT_DIR="$SYSROOT"
	export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
	export MAKESYSPATH="$ROOT/BSD/share/mk"
	mkdir -p "$MAKEOBJDIRPREFIX/tools"
	TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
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
	(cd "Libraries/Libsystem/libsystem_info" && env -u SUBDIR bmake -j${C121_JOBS:-4} $BM_ARGS)
	shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_info.dylib"
	;;
esac
echo "C121-build: PASS"
