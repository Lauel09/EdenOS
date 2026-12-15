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
[ -n "$BASE" ] || { echo "C141-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C141
COORD=$BASE/../coord
OUT=${C141_OUT:-$BASE/../out/C141}
PROBE=C141-probe
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probe()
{
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-non-power-of-two-alignment -Wno-pointer-sign \
		-o "$OUT/host/$PROBE" "tools/tests/$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-non-power-of-two-alignment -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/$PROBE" "tools/tests/$PROBE.c"
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C141-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C141 %s C141-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probe
	;;
--golden)
	build_probe
	"$OUT/host/$PROBE" > "$OUT/g1.txt" 2>/dev/null
	"$OUT/host/$PROBE" > "$OUT/g2.txt" 2>/dev/null
	diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
		echo "C141-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/g1.txt" "tools/tests/$PROBE.host.txt"
	shasum -a 256 "tools/tests/$PROBE.host.txt"
	;;
--check-host)
	build_probe
	"$OUT/host/$PROBE" --check "tools/tests/$PROBE.host.txt"
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C141"
	cp -f "$OUT/guest/$PROBE" "$SYSROOT/usr/local/bin/$PROBE"
	cp -f "tools/tests/$PROBE.host.txt" "$SYSROOT/usr/local/share/C141/$PROBE.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/$PROBE" "$SYSROOT/usr/local/share/C141/$PROBE.host.txt"
	;;
--stage-regress)
	C138_OUT="$OUT/regress-c138" sh tools/tests/C138-build.sh --build >/dev/null
	C134_OUT="$OUT/regress-c134" sh tools/tests/C134-build.sh --build >/dev/null
	C130_OUT="$OUT/regress-c130" sh tools/tests/C130-build.sh --build >/dev/null
	C114_OUT="$OUT/regress-c114" sh tools/tests/C114-build.sh --build >/dev/null
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C138" \
		"$SYSROOT/usr/local/share/C134" "$SYSROOT/usr/local/share/C130" \
		"$SYSROOT/usr/local/share/C114"
	cp -f "$OUT/regress-c138/guest/C138-probe" "$SYSROOT/usr/local/bin/C138-probe"
	cp -f "tools/tests/C138-probe.host.txt" "$SYSROOT/usr/local/share/C138/C138-probe.host.txt"
	cp -f "$OUT/regress-c134/guest/C134-probe" "$SYSROOT/usr/local/bin/C134-probe"
	cp -f "tools/tests/C134-probe.host.txt" "$SYSROOT/usr/local/share/C134/C134-probe.host.txt"
	cp -f "$OUT/regress-c130/guest/C130-probe" "$SYSROOT/usr/local/bin/C130-probe"
	cp -f "tools/tests/C130-probe.host.txt" "$SYSROOT/usr/local/share/C130/C130-probe.host.txt"
	for p in lprobe fprobe tprobe pprobe; do
		cp -f "$OUT/regress-c114/guest/C114-$p" "$SYSROOT/usr/local/bin/C114-$p"
		cp -f "tools/tests/C114-$p.host.txt" "$SYSROOT/usr/local/share/C114/C114-$p.host.txt"
	done
	shasum -a 256 "$SYSROOT/usr/local/bin/C138-probe" "$SYSROOT/usr/local/share/C138/C138-probe.host.txt" \
		"$SYSROOT/usr/local/bin/C134-probe" "$SYSROOT/usr/local/share/C134/C134-probe.host.txt" \
		"$SYSROOT/usr/local/bin/C130-probe" "$SYSROOT/usr/local/share/C130/C130-probe.host.txt" \
		"$SYSROOT/usr/local/bin/C114-lprobe" "$SYSROOT/usr/local/bin/C114-fprobe" \
		"$SYSROOT/usr/local/bin/C114-tprobe" "$SYSROOT/usr/local/bin/C114-pprobe" \
		"$SYSROOT/usr/local/share/C114/C114-lprobe.host.txt" "$SYSROOT/usr/local/share/C114/C114-fprobe.host.txt" \
		"$SYSROOT/usr/local/share/C114/C114-tprobe.host.txt" "$SYSROOT/usr/local/share/C114/C114-pprobe.host.txt"
	;;
--libs)
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C141"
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
		val=$(env -u SUBDIR timeout 5 bmake $BM_ARGS -V "$v" 2>/dev/null || true)
		[ -n "$val" ] && export "$v=$val"
	done
	export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
	export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
	export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
	export SHLIB_FULLVERSION=
	unset MACOSX_DEPLOYMENT_TARGET
	lock
	(cd "Libraries/Libsystem/libsystem_malloc" && env -u SUBDIR bmake -j${C141_JOBS:-2} $BM_ARGS)
	shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_malloc.dylib"
	;;
*)
	echo "usage: C141-build.sh --build|--golden|--check-host|--stage|--stage-regress|--libs" >&2
	exit 2
	;;
esac
echo "C141-build: PASS"
