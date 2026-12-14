#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B25 CommonCrypto/TLS differential build.
#   host  - build the probe against Apple libcommonCrypto and record the golden
#   eden  - build the same probe with the Eden CommonCrypto sources linked in,
#           so their symbols shadow the system ones, and run it on the host
#   fw    - build the real libcommonCrypto.dylib and stage probe + gate
# Usage: B25-build.sh [host] [eden] [fw]
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
if [ -d "$ROOT/../../coord" ] && [ -d "$ROOT/../../build" ]; then EDEN_TOP=$ROOT/../..; fi
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B25
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B25}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B25}
mkdir -p "$OUT" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}
CCSRC=Libraries/Libsystem/CommonCrypto
CCFILES="X4CommonDigest.c Z7CommonCorecrypto.c C10CommonCrypto.c D3GCM.c D3CAST.c D3BLOWFISH.c D3SPI.c D3KDF.c D4BN.c D3RSA.c D4EC.c D4BNapi.c D4DH.c B14ccder.c B14shims.c"
PROBE=$ROOT/tools/tests/B25-ccprobe.c

_t=host
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 \
		-o "$OUT/B25-ccprobe" "$PROBE"
	"$OUT/B25-ccprobe" > "$OUT/B25-ccprobe.host.txt" 2> "$OUT/B25-ccprobe.host.err" || \
		echo "B25-build: host probe rc=$?" >&2
	cp -f "$OUT/B25-ccprobe.host.txt" "$ROOT/tools/tests/B25-ccprobe.host.txt"
	wc -l < "$OUT/B25-ccprobe.host.txt"
fi

_t=eden
if want "$@"; then
	TOBJ=$OUT/tobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ"
	INC="-I$ROOT/$CCSRC -I$ROOT/Kernel/Extensions/corecrypto/include"
	for f in $CCFILES; do
		clang -O1 -w -DEDEN_BUILD $INC -c "$ROOT/$CCSRC/$f" -o "$TOBJ/${f%.c}.o"
	done
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 $INC \
		-DEDEN_BUILD -c "$PROBE" -o "$TOBJ/B25-ccprobe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/B25-ccprobe.eden" "$TOBJ"/*.o
	"$OUT/B25-ccprobe.eden" > "$OUT/B25-ccprobe.eden.txt" 2> "$OUT/B25-ccprobe.eden.err" || \
		echo "B25-build: eden probe rc=$?" >&2
	if diff -u "$OUT/B25-ccprobe.host.txt" "$OUT/B25-ccprobe.eden.txt" > "$OUT/B25-ccprobe.diff"; then
		echo "B25-build: eden-on-host MATCH"
	else
		echo "B25-build: eden-on-host DIFF $(grep -c '^[-+][^-+]' "$OUT/B25-ccprobe.diff") lines (out/B25/B25-ccprobe.diff)"
	fi
fi

_t=tls
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 \
		-o "$OUT/B25-tlsprobe" "$ROOT/tools/tests/B25-tlsprobe.c" \
		-framework Security -framework CoreFoundation
	TOBJ=$OUT/tlsobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ"
	INC="-I$ROOT/Frameworks/Security/eden -I$ROOT/$CCSRC"
	for f in SecEdenTLS.c SecEdenTrust.c SecEdenX509.c SecEdenRSA.c SecEdenEC.c SecEdenKeys.c SecEdenKeychain.c SecEdenCode.c SecEdenStubs.c; do
		clang -O1 -w -Wno-deprecated-declarations -DEDEN_BUILD $INC -c "$ROOT/Frameworks/Security/eden/$f" -o "$TOBJ/${f%.c}.o"
	done
	for f in $CCFILES; do
		clang -O1 -w -DEDEN_BUILD $INC -I$ROOT/Kernel/Extensions/corecrypto/include -c "$ROOT/$CCSRC/$f" -o "$TOBJ/cc-${f%.c}.o"
	done
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 $INC \
		-DEDEN_BUILD -c "$ROOT/tools/tests/B25-tlsprobe.c" -o "$TOBJ/B25-tlsprobe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/B25-tlsprobe.eden" "$TOBJ"/*.o -framework CoreFoundation
fi

_t=fw
if want "$@"; then
	LOCK=$COORD/buildlock
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B25-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf 'B25 %s B25-build\n' "$$" > "$LOCK/owner"
	trap 'rm -rf "$LOCK"' EXIT INT TERM
	WRAP=$OUT/tools
	mkdir -p "$WRAP"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang" > "$WRAP/clang-arm64"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang++" > "$WRAP/clang++-arm64"
	chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
	MAKEOBJDIR=$OUT/obj/CommonCrypto
	mkdir -p "$MAKEOBJDIR"
	export MAKEOBJDIR
	export TARGET_ARCH=arm64 SYSROOT_DIR RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX MAKESYSPATH=$ROOT/BSD/share/mk MACOS_VERSION_MIN=10.15
	for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR TOOLS DEVEL; do eval "val=\$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)"; [ -n "$val" ] && export "$v=$val"; done
	export ROOT_BINARY_DIR=$BUILD TOOLS=$TC/usr/bin
	export CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" LD=$TC/usr/bin/ld64
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/$CCSRC" all ) || { echo "B25-build: CommonCrypto rc=$?" >&2; exit 1; }
	ISD=$SYSROOT_DIR/usr/lib/system
	PD=$SYSROOT_DIR/usr/local/bin
	GD=$SYSROOT_DIR/usr/local/share/B25
	mkdir -p "$ISD" "$PD" "$GD"
	cp -f "$MAKEOBJDIR/libcommonCrypto.dylib" "$ISD/libcommonCrypto.dylib"
	cp -f "$OUT/B25-ccprobe" "$PD/B25-ccprobe"
	cp -f "$ROOT/tools/tests/B25-gate.sh" "$PD/B25-gate.sh"
	chmod +x "$PD/B25-gate.sh"
	cp -f "$OUT/B25-ccprobe.host.txt" "$GD/B25-ccprobe.host.txt"
	shasum -a 256 "$ISD/libcommonCrypto.dylib" "$PD/B25-ccprobe" "$PD/B25-gate.sh" "$GD/B25-ccprobe.host.txt"
fi
_t=sec
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 \
		-o "$OUT/B25-secprobe" "$ROOT/tools/tests/B25-secprobe.c" \
		-framework Security -framework CoreFoundation
	TOBJ=$OUT/secobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ"
	INC="-I$ROOT/Frameworks/Security/eden -I$ROOT/$CCSRC"
	for f in SecEdenTLS.c SecEdenTrust.c SecEdenX509.c SecEdenRSA.c SecEdenEC.c SecEdenKeys.c SecEdenKeychain.c SecEdenCode.c SecEdenStubs.c; do
		clang -O1 -w -Wno-deprecated-declarations -DEDEN_BUILD $INC -c "$ROOT/Frameworks/Security/eden/$f" -o "$TOBJ/${f%.c}.o"
	done
	for f in $CCFILES; do
		clang -O1 -w -DEDEN_BUILD $INC -I$ROOT/Kernel/Extensions/corecrypto/include -c "$ROOT/$CCSRC/$f" -o "$TOBJ/cc-${f%.c}.o"
	done
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 $INC \
		-DEDEN_BUILD -c "$ROOT/tools/tests/B25-secprobe.c" -o "$TOBJ/B25-secprobe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/B25-secprobe.eden" "$TOBJ"/*.o -framework CoreFoundation
	"$OUT/B25-secprobe.eden" "$OUT/certs/ca.pem" "$OUT/certs/srv.pem" > "$OUT/B25-secprobe.eden.txt" 2> "$OUT/B25-secprobe.eden.err" || \
		echo "B25-build: eden secprobe rc=$?" >&2
	cat "$OUT/B25-secprobe.eden.txt"
fi

_t=secfw
if want "$@"; then
	LOCK=$COORD/buildlock
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B25-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf 'B25 %s B25-build\n' "$$" > "$LOCK/owner"
	trap 'rm -rf "$LOCK"' EXIT INT TERM
	WRAP=$OUT/tools
	mkdir -p "$WRAP" "$OUT/sdkinc/CoreFoundation"
	for h in CFAttributedString.h CFFileDescriptor.h CFNotificationCenter.h CFStringTokenizer.h; do
		ln -sf "$ROOT/Frameworks/CoreFoundation/$h" "$OUT/sdkinc/CoreFoundation/$h"
	done
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang" > "$WRAP/clang-arm64"
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang++" > "$WRAP/clang++-arm64"
	chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
	export TARGET_ARCH=arm64 SYSROOT_DIR RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX MAKESYSPATH=$ROOT/BSD/share/mk MACOS_VERSION_MIN=10.15
	for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR TOOLS DEVEL; do eval "val=\$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)"; [ -n "$val" ] && export "$v=$val"; done
	export ROOT_BINARY_DIR=$BUILD TOOLS=$TC/usr/bin
	export CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" LD=$TC/usr/bin/ld64
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B25-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B25-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	PD=$SYSROOT_DIR/usr/local/bin
	GD=$SYSROOT_DIR/usr/local/share/B25
	mkdir -p "$ISD" "$PD" "$GD"
	cp -f "$OUT/Security" "$ISD/Security"
	cp -f "$OUT/B25-secprobe" "$PD/B25-secprobe"
	cp -f "$ROOT/tools/tests/B25-secgate.sh" "$PD/B25-secgate.sh"
	chmod +x "$PD/B25-secgate.sh"
	cp -f "$OUT/certs/ca.pem" "$GD/ca.pem"
	cp -f "$OUT/certs/srv.pem" "$GD/srv.pem"
	cp -f "$OUT/B25-secprobe.eden.txt" "$GD/B25-secprobe.eden.txt"
	shasum -a 256 "$ISD/Security" "$PD/B25-secprobe" "$PD/B25-secgate.sh" "$GD/ca.pem" "$GD/srv.pem" "$GD/B25-secprobe.eden.txt"
fi
echo "B25-build: OK SYSROOT=$SYSROOT_DIR"
