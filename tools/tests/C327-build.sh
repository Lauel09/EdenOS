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
[ -n "$BASE" ] || { echo "C327-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C327
COORD=$BASE/../coord
OUT=${C327_OUT:-$BASE/../out/C327}
PROBE=C327-probe
SURVEY=C154-survey
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probe()
{
	xcrun clang -O1 -fblocks -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-non-power-of-two-alignment -Wno-pointer-sign \
		-o "$OUT/host/$PROBE" "tools/tests/$PROBE.c"
	xcrun clang -O1 -fblocks -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-non-power-of-two-alignment -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/$PROBE" "tools/tests/$PROBE.c"
}

build_survey()
{
	xcrun clang -O1 -fblocks -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-non-power-of-two-alignment -Wno-pointer-sign \
		-o "$OUT/host/$SURVEY" "tools/tests/$SURVEY.c"
}

golden_env()
{
	_suffix=$1; _env=$2; _groups=$3
	build_probe
	: > "$OUT/g-$_suffix.1"
	: > "$OUT/g-$_suffix.2"
	for _group in $(echo "$_groups" | tr ',' ' '); do
		env $_env C327_ONLY=$_group "$OUT/host/$PROBE" --golden >> "$OUT/g-$_suffix.1" 2>/dev/null
		env $_env C327_ONLY=$_group "$OUT/host/$PROBE" --golden >> "$OUT/g-$_suffix.2" 2>/dev/null
	done
	diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" >/dev/null || {
		echo "C327-build: FAIL $_suffix host output not deterministic" >&2
		diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/g-$_suffix.1" "tools/tests/$PROBE.$_suffix.host.txt"
	shasum -a 256 "tools/tests/$PROBE.$_suffix.host.txt"
}

golden_full()
{
	_suffix=$1; _env=$2
	build_probe
	env $_env "$OUT/host/$PROBE" --golden > "$OUT/g-$_suffix.1" 2>/dev/null
	env $_env "$OUT/host/$PROBE" --golden > "$OUT/g-$_suffix.2" 2>/dev/null
	diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" >/dev/null || {
		echo "C327-build: FAIL $_suffix host output not deterministic" >&2
		diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" | head -20 >&2
		exit 1
	}
	if [ "$_suffix" = base ]; then
		_dst="tools/tests/$PROBE.host.txt"
	else
		_dst="tools/tests/$PROBE.$_suffix.host.txt"
	fi
	cp -f "$OUT/g-$_suffix.1" "$_dst"
	shasum -a 256 "$_dst"
}

check_full()
{
	_suffix=$1; _env=$2
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	_g="tools/tests/$PROBE.$_suffix.host.txt"
	[ -n "$_suffix" ] || _g="tools/tests/$PROBE.host.txt"
	_rc=0
	env $_env DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "$_g" "$FRESH" || _rc=$?
	rm -f "$FRESH"
	exit $_rc
}

check_env()
{
	_suffix=$1; _env=$2; _groups=$3
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	_rc=0
	env $_env C327_ONLY=$_groups DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.$_suffix.host.txt" "$FRESH" || _rc=$?
	rm -f "$FRESH"
	exit $_rc
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C327-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C327 %s C327-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probe
	;;
--survey)
	build_survey
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$SURVEY" "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" > "$OUT/survey.txt" 2>&1 || true
	grep -c ' NE$' "$OUT/survey.txt" || true
	grep ' NE$' "$OUT/survey.txt" | head -60 || true
	;;
--golden)
	golden_full base ""
	;;
--golden-scribble)
	golden_full scribble "MallocScribble=1"
	;;
--golden-guard-scribble)
	golden_env guard-scribble "MallocScribble=1 MallocGuardEdges=all" guard_scribble10,guard_env_matrix12,realloc_dealloc13,env_knobs14
	;;
--golden-nano-scribble)
	golden_env nano-scribble "MallocNanoZone=1 MallocScribble=1" guard_scribble10,nano_transitions12,nano_transitions13,env_knobs14
	;;
--golden-guard-nano-scribble)
	golden_env guard-nano-scribble "MallocScribble=1 MallocGuardEdges=1 MallocNanoZone=1" guard_scribble10,guard_env_matrix12,realloc_dealloc13,env_knobs14,nano_transitions12
	;;
--golden-align-env-scribble-guard)
	golden_env align-env-scribble-guard "MallocScribble=1 MallocGuardEdges=1" align_env10,env_knobs14
	;;
--golden-align-env-scribble-nano)
	golden_env align-env-scribble-nano "MallocScribble=1 MallocNanoZone=1" align_env10,env_knobs14
	;;
--golden-align-env-scribble-guard-nano)
	golden_env align-env-scribble-guard-nano "MallocScribble=1 MallocGuardEdges=1 MallocNanoZone=1" align_env10,env_knobs14
	;;
--golden-align-env-nano0)
	golden_env align-env-nano0 "MallocNanoZone=0" align_env10,env_knobs14
	;;
--golden-align-env-guard-all)
	golden_env align-env-guard-all "MallocGuardEdges=all" align_env10,env_knobs14
	;;
--golden-checkheap)
	golden_env checkheap "MallocCheckHeapStart=2 MallocCheckHeapEach=3" env_checkheap11,env_knobs14
	;;
--golden-nano-v1)
	golden_env nano-v1 "MallocNanoZone=V1" nano_modes11,nano_transitions12,nano_transitions13,env_knobs14
	;;
--check-host)
	check_full "" ""
	;;
--check-host-scribble)
	check_full scribble "MallocScribble=1"
	;;
--check-host-guard-scribble)
	check_env guard-scribble "MallocScribble=1 MallocGuardEdges=all" guard_scribble10,guard_env_matrix12,realloc_dealloc13,env_knobs14
	;;
--check-host-nano-scribble)
	check_env nano-scribble "MallocNanoZone=1 MallocScribble=1" guard_scribble10,nano_transitions12,nano_transitions13,env_knobs14
	;;
--check-host-guard-nano-scribble)
	check_env guard-nano-scribble "MallocScribble=1 MallocGuardEdges=1 MallocNanoZone=1" guard_scribble10,guard_env_matrix12,realloc_dealloc13,env_knobs14,nano_transitions12
	;;
--check-host-align-env-scribble-guard)
	check_env align-env-scribble-guard "MallocScribble=1 MallocGuardEdges=1" align_env10,env_knobs14
	;;
--check-host-align-env-scribble-nano)
	check_env align-env-scribble-nano "MallocScribble=1 MallocNanoZone=1" align_env10,env_knobs14
	;;
--check-host-align-env-scribble-guard-nano)
	check_env align-env-scribble-guard-nano "MallocScribble=1 MallocGuardEdges=1 MallocNanoZone=1" align_env10,env_knobs14
	;;
--check-host-align-env-nano0)
	check_env align-env-nano0 "MallocNanoZone=0" align_env10,env_knobs14
	;;
--check-host-align-env-guard-all)
	check_env align-env-guard-all "MallocGuardEdges=all" align_env10,env_knobs14
	;;
--check-host-checkheap)
	check_env checkheap "MallocCheckHeapStart=2 MallocCheckHeapEach=3" env_checkheap11,env_knobs14
	;;
--check-host-nano-v1)
	check_env nano-v1 "MallocNanoZone=V1" nano_modes11,nano_transitions12,nano_transitions13,env_knobs14
	;;
--probe-fresh)
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" "$FRESH" > "$OUT/fresh.txt" 2>&1 || true
	rm -f "$FRESH"
	grep -c 'C226-DIFF' "$OUT/fresh.txt" || true
	grep 'C226-DIFF' "$OUT/fresh.txt" | head -200 || true
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C327"
	cp -f "$OUT/guest/$PROBE" "$SYSROOT/usr/local/bin/$PROBE"
	for g in "tools/tests/$PROBE"*.host.txt; do
		cp -f "$g" "$SYSROOT/usr/local/share/C327/"
	done
	shasum -a 256 "$SYSROOT/usr/local/bin/$PROBE" "$SYSROOT"/usr/local/share/C327/$PROBE*.host.txt
	;;
--libs)
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C327"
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
	: "${TOOLS:=$TC/usr/bin}"
	export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
	export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
	export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
	export SHLIB_FULLVERSION=
	unset MACOSX_DEPLOYMENT_TARGET
	lock
	(cd "Libraries/Libsystem/libsystem_malloc" && env -u SUBDIR bmake -j${C327_JOBS:-4} $BM_ARGS)
	shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_malloc.dylib"
	;;
*)
	echo "usage: C327-build.sh --build|--survey|--golden|--golden-scribble|--golden-guard-scribble|--golden-nano-scribble|--golden-guard-nano-scribble|--golden-align-env-scribble-guard|--golden-align-env-scribble-nano|--golden-align-env-scribble-guard-nano|--golden-align-env-nano0|--golden-align-env-guard-all|--golden-checkheap|--golden-nano-v1|--check-host|--check-host-scribble|--check-host-guard-scribble|--check-host-nano-scribble|--check-host-guard-nano-scribble|--check-host-align-env-scribble-guard|--check-host-align-env-scribble-nano|--check-host-align-env-scribble-guard-nano|--check-host-align-env-nano0|--check-host-align-env-guard-all|--check-host-checkheap|--check-host-nano-v1|--probe-fresh|--stage|--libs" >&2
	exit 2
	;;
esac
echo "C327-build: PASS"
