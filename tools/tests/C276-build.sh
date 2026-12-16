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
[ -n "$BASE" ] || { echo "C276-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C276
COORD=$BASE/../coord
OUT=${C276_OUT:-$BASE/../out/C276}
PROBE=C276-probe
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
	_suffix=$1; _env=$2; _group=$3
	build_probe
	env $_env C276_ONLY=$_group "$OUT/host/$PROBE" --golden > "$OUT/g-$_suffix.1" 2>/dev/null
	env $_env C276_ONLY=$_group "$OUT/host/$PROBE" --golden > "$OUT/g-$_suffix.2" 2>/dev/null
	diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" >/dev/null || {
		echo "C276-build: FAIL $_suffix host output not deterministic" >&2
		diff -u "$OUT/g-$_suffix.1" "$OUT/g-$_suffix.2" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/g-$_suffix.1" "tools/tests/$PROBE.$_suffix.host.txt"
	shasum -a 256 "tools/tests/$PROBE.$_suffix.host.txt"
}

check_env()
{
	_suffix=$1; _env=$2; _group=$3
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	env $_env C276_ONLY=$_group DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.$_suffix.host.txt" "$FRESH"
	rc=$?
	rm -f "$FRESH"
	exit $rc
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C276-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C270 %s C276-build\n' "$$" > "$COORD/buildlock/owner"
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
	build_probe
	"$OUT/host/$PROBE" --golden > "$OUT/g1.txt" 2>/dev/null
	"$OUT/host/$PROBE" --golden > "$OUT/g2.txt" 2>/dev/null
	diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
		echo "C276-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/g1.txt" "tools/tests/$PROBE.host.txt"
	shasum -a 256 "tools/tests/$PROBE.host.txt"
	;;
--golden-scribble)
	build_probe
	MallocScribble=1 "$OUT/host/$PROBE" --golden > "$OUT/gs1.txt" 2>/dev/null
	MallocScribble=1 "$OUT/host/$PROBE" --golden > "$OUT/gs2.txt" 2>/dev/null
	diff -u "$OUT/gs1.txt" "$OUT/gs2.txt" >/dev/null || {
		echo "C276-build: FAIL scribble host output not deterministic" >&2
		diff -u "$OUT/gs1.txt" "$OUT/gs2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/gs1.txt" "tools/tests/$PROBE.scribble.host.txt"
	shasum -a 256 "tools/tests/$PROBE.scribble.host.txt"
	;;
--check-host)
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.host.txt" "$FRESH"
	rc=$?
	rm -f "$FRESH"
	exit $rc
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
--golden-guard)
	build_probe
	MallocGuardEdges=1 C276_ONLY=guard_env "$OUT/host/$PROBE" --golden > "$OUT/gg1.txt" 2>/dev/null
	MallocGuardEdges=1 C276_ONLY=guard_env "$OUT/host/$PROBE" --golden > "$OUT/gg2.txt" 2>/dev/null
	diff -u "$OUT/gg1.txt" "$OUT/gg2.txt" >/dev/null || {
		echo "C276-build: FAIL guard host output not deterministic" >&2
		diff -u "$OUT/gg1.txt" "$OUT/gg2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/gg1.txt" "tools/tests/$PROBE.guard.host.txt"
	shasum -a 256 "tools/tests/$PROBE.guard.host.txt"
	;;
--golden-nano)
	build_probe
	MallocNanoZone=0 C276_ONLY=env_nano2 "$OUT/host/$PROBE" --golden > "$OUT/gn1.txt" 2>/dev/null
	MallocNanoZone=0 C276_ONLY=env_nano2 "$OUT/host/$PROBE" --golden > "$OUT/gn2.txt" 2>/dev/null
	diff -u "$OUT/gn1.txt" "$OUT/gn2.txt" >/dev/null || {
		echo "C276-build: FAIL nano host output not deterministic" >&2
		diff -u "$OUT/gn1.txt" "$OUT/gn2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/gn1.txt" "tools/tests/$PROBE.nano.host.txt"
	shasum -a 256 "tools/tests/$PROBE.nano.host.txt"
	;;
--golden-checkheap)
	golden_env checkheap "MallocCheckHeapStart=2 MallocCheckHeapEach=3" env_checkheap
	;;
--golden-nano1)
	golden_env nano1 "MallocNanoZone=1" nano_v1
	;;
--golden-guard-all)
	golden_env guard-all "MallocGuardEdges=all" guard_all
	;;
--check-host-checkheap)
	check_env checkheap "MallocCheckHeapStart=2 MallocCheckHeapEach=3" env_checkheap
	;;
--check-host-nano1)
	check_env nano1 "MallocNanoZone=1" nano_v1
	;;
--check-host-guard-all)
	check_env guard-all "MallocGuardEdges=all" guard_all
	;;
--golden-nano-guard)
	golden_env nano-guard "MallocNanoZone=1 MallocGuardEdges=1" nano_guard
	;;
--check-host-nano-guard)
	check_env nano-guard "MallocNanoZone=1 MallocGuardEdges=1" nano_guard
	;;
--golden-checkheap-abort)
	golden_env checkheap-abort "MallocCheckHeapAbort=1 MallocCheckHeapStart=2 MallocCheckHeapEach=3 MallocScribble=1" checkheap_abort
	;;
--check-host-checkheap-abort)
	check_env checkheap-abort "MallocCheckHeapAbort=1 MallocCheckHeapStart=2 MallocCheckHeapEach=3 MallocScribble=1" checkheap_abort
	;;
--check-host-scribble)
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	MallocScribble=1 DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.scribble.host.txt" "$FRESH"
	rc=$?
	rm -f "$FRESH"
	exit $rc
	;;
--check-host-guard)
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	MallocGuardEdges=1 C276_ONLY=guard_env DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.guard.host.txt" "$FRESH"
	rc=$?
	rm -f "$FRESH"
	exit $rc
	;;
--check-host-nano)
	build_probe
	mkdir -p "$OUT/dylib"
	ln -sf "$SYSROOT/usr/lib/system/libCrashReporterClient.dylib" "$OUT/dylib/"
	FRESH="$OUT/dylib/libsystem_malloc-fresh-$$.dylib"
	cp -f "$SYSROOT/usr/lib/system/libsystem_malloc.dylib" "$FRESH"
	MallocNanoZone=0 C276_ONLY=env_nano2 DYLD_LIBRARY_PATH="$OUT/dylib" "$OUT/host/$PROBE" --check-e "tools/tests/$PROBE.nano.host.txt" "$FRESH"
	rc=$?
	rm -f "$FRESH"
	exit $rc
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C276"
	cp -f "$OUT/guest/$PROBE" "$SYSROOT/usr/local/bin/$PROBE"
	cp -f "tools/tests/$PROBE.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.host.txt"
	cp -f "tools/tests/$PROBE.scribble.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.scribble.host.txt"
	cp -f "tools/tests/$PROBE.guard.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.guard.host.txt"
	cp -f "tools/tests/$PROBE.nano.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano.host.txt"
	cp -f "tools/tests/$PROBE.checkheap.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.checkheap.host.txt"
	cp -f "tools/tests/$PROBE.nano1.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano1.host.txt"
	cp -f "tools/tests/$PROBE.guard-all.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.guard-all.host.txt"
	cp -f "tools/tests/$PROBE.nano-guard.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano-guard.host.txt"
	cp -f "tools/tests/$PROBE.checkheap-abort.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.checkheap-abort.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/$PROBE" "$SYSROOT/usr/local/share/C276/$PROBE.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.scribble.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.guard.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.checkheap.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano1.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.guard-all.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.nano-guard.host.txt" "$SYSROOT/usr/local/share/C276/$PROBE.checkheap-abort.host.txt"
	;;
--libs)
	export TARGET_ARCH=arm64
	export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C276"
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
	(cd "Libraries/Libsystem/libsystem_malloc" && env -u SUBDIR bmake -j${C276_JOBS:-4} $BM_ARGS)
	shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_malloc.dylib"
	;;
*)
	echo "usage: C276-build.sh --build|--survey|--golden|--golden-scribble|--golden-guard|--golden-nano|--golden-checkheap|--golden-nano1|--golden-guard-all|--check-host|--check-host-scribble|--check-host-guard|--check-host-nano|--check-host-checkheap|--check-host-nano1|--check-host-guard-all|--probe-fresh|--stage|--libs" >&2
	exit 2
	;;
esac
echo "C276-build: PASS"
