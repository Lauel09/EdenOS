#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B52 build helper: host probe golden, host-linked Eden probe, arm64 framework.
# Usage: B52-build.sh [host] [eden] [fw]   (default: all)
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
if [ -d "$ROOT/../../coord" ] && [ -d "$ROOT/../../build" ]; then EDEN_TOP=$ROOT/../..; fi
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
LANE=B52
OUT=$ROOT/out/$LANE
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-$LANE}

# The canonical SDK is ${BUILD}/Developer/.../ravynOS-arm64.sdk; when that tree
# has been pruned, reuse the newest built SDK from an objdir.
sdk_ok() { [ -d "$1/usr/include" ] && [ -e "$1/usr/lib/libSystem.tbd" ]; }
SDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
if ! sdk_ok "$SDK"; then
	SDK=
	for d in "$BUILD"/out/arm64-obj-*/sdk/ravynOS-arm64.sdk; do
		[ -d "$d" ] || continue
		if sdk_ok "$d"; then SDK=$d; break; fi
	done
fi
[ -n "$SDK" ] && sdk_ok "$SDK" || { echo "B52-build: no usable ravynOS arm64 SDK (set RAVYN_SDKROOT)" >&2; exit 1; }
TC=${TOOLCHAIN_DIR:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}

mkdir -p "$OUT" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}

probe_srcs() {
	sed -n 's/^SRCS = //p' "$ROOT/Frameworks/Security/Makefile" | tr ' ' '\n' | sed 's|^|Frameworks/Security/|'
}

# Host tools: use the lane toolchain when present, otherwise wrap the host one.
make_tools() {
	W=$OUT/tools
	mkdir -p "$W"
	if [ -x "$TC/usr/bin/clang" ]; then CLANG=$TC/usr/bin/clang; else CLANG=/usr/bin/clang; fi
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$CLANG" > "$W/clang"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$CLANG" > "$W/clang++"
	chmod +x "$W/clang" "$W/clang++"
	for t in ar ranlib nm strip lipo libtool dsymutil as size otool install_name_tool; do
		if [ -x "$TC/usr/bin/$t" ]; then ln -sf "$TC/usr/bin/$t" "$W/$t"
		elif [ -x "/usr/bin/$t" ]; then ln -sf "/usr/bin/$t" "$W/$t"; fi
	done
	if [ -x "$TC/usr/bin/ld64" ]; then ln -sf "$TC/usr/bin/ld64" "$W/ld64"; else ln -sf /usr/bin/ld "$W/ld64"; fi
}

PROBE=$ROOT/tools/tests/$LANE-probe.c
_t=host
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 -I "$ROOT/tools/tests" -o "$OUT/$LANE-probe" "$PROBE" -framework Security -framework CoreFoundation
	timeout 120 "$OUT/$LANE-probe" all > "$OUT/$LANE-probe.host.txt" 2> "$OUT/$LANE-probe.host.err" || echo "B52-build: host probe rc=$?" >&2
	timeout 120 "$OUT/$LANE-probe" all > "$OUT/$LANE-probe.host2.txt" 2> "$OUT/$LANE-probe.host2.err" || echo "B52-build: host probe2 rc=$?" >&2
	if cmp -s "$OUT/$LANE-probe.host.txt" "$OUT/$LANE-probe.host2.txt"; then echo "B52-build: host runs identical"; else echo "B52-build: HOST RUNS DIFFER" >&2; diff "$OUT/$LANE-probe.host.txt" "$OUT/$LANE-probe.host2.txt" | head -n 40; fi
	cp -f "$OUT/$LANE-probe.host.txt" "$ROOT/tools/tests/$LANE-probe.host.txt"
	wc -l < "$OUT/$LANE-probe.host.txt"
fi
_t=eden
if want "$@"; then
	TOBJ=$OUT/tobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ" "$OUT/hostinc/Security" "$OUT/eden" "$OUT/home-eden" "$OUT/tmp"
	printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
	: > "$OUT/hostinc/Security/SecAsn1Coder.h"
	: > "$OUT/hostinc/Security/SecAsn1Templates.h"
	INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include -I$ROOT/tools/tests"
	for f in $(probe_srcs) Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/B14ccder.c Libraries/Libsystem/CommonCrypto/B14shims.c; do
		clang -O1 -w -fblocks -mmacosx-version-min=10.15 -DEDEN_BUILD $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c).o"
	done
	clang -O1 -w -fblocks -mmacosx-version-min=10.15 $INC -DEDEN_BUILD -c "$PROBE" -o "$TOBJ/$LANE-probe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/$LANE-probe" "$TOBJ"/*.o -framework CoreFoundation -lproc -lz
	HOME=$OUT/home-eden TMPDIR=$OUT/tmp timeout 180 "$OUT/eden/$LANE-probe" all > "$OUT/$LANE-probe.eden.txt" 2> "$OUT/$LANE-probe.eden.err" || echo "B52-build: eden probe rc=$?" >&2
	cp -f "$OUT/$LANE-probe.eden.txt" "$ROOT/tools/tests/$LANE-probe.eden.txt"
	if diff -u "$OUT/$LANE-probe.host.txt" "$OUT/$LANE-probe.eden.txt" > "$OUT/$LANE.diff"; then echo "B52-build: host MATCH"; else echo "B52-build: host DIFF $(grep -c '^[-+][^-+]' "$OUT/$LANE.diff") lines (out/$LANE/$LANE.diff)"; fi
fi
_t=fw
if want "$@"; then
	make_tools
	LOCK=$COORD/buildlock
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B52-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf '%s %s B52-build\n' "$LANE" "$$" > "$LOCK/owner"
	trap 'rm -rf "$LOCK"' EXIT INT TERM
	mkdir -p "$OUT/sdkinc/CoreFoundation"
	for h in CFAttributedString.h CFFileDescriptor.h CFNotificationCenter.h CFStringTokenizer.h; do
		ln -sf "$ROOT/Frameworks/CoreFoundation/$h" "$OUT/sdkinc/CoreFoundation/$h"
	done
	export TARGET_ARCH=arm64 SYSROOT_DIR RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX MAKESYSPATH=$ROOT/BSD/share/mk MACOS_VERSION_MIN=10.15
	export TOOLS=$OUT/tools
	for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR DEVEL; do eval "val=\$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)"; [ -n "$val" ] && export "$v=$val"; done
	export ROOT_BINARY_DIR=$BUILD
	export CC=$OUT/tools/clang CXX=$OUT/tools/clang++ LD=$OUT/tools/ld64 AR=$OUT/tools/ar RANLIB=$OUT/tools/ranlib
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j4 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B52-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B52-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	PD=$SYSROOT_DIR/usr/local/bin
	GD=$SYSROOT_DIR/usr/local/share/$LANE
	mkdir -p "$ISD" "$PD" "$GD"
	cp -f "$OUT/Security" "$ISD/Security"
	if [ -f "$OUT/eden/$LANE-probe" ]; then
		cp -f "$OUT/eden/$LANE-probe" "$PD/$LANE-probe"
		cp -f "$ROOT/tools/tests/$LANE-gate.sh" "$PD/$LANE-gate.sh"
		chmod +x "$PD/$LANE-gate.sh"
		cp -f "$ROOT/tools/tests/$LANE-probe.host.txt" "$GD/$LANE-probe.host.txt"
		cp -f "$ROOT/tools/tests/$LANE-probe.eden.txt" "$GD/$LANE-probe.eden.txt"
		shasum -a 256 "$ISD/Security" "$PD/$LANE-probe" "$PD/$LANE-gate.sh" "$GD/$LANE-probe.host.txt" "$GD/$LANE-probe.eden.txt"
	else
		shasum -a 256 "$ISD/Security"
	fi
fi
echo "B52-build: OK SYSROOT=$SYSROOT_DIR SDK=$SDK"
