#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
if [ -d "$ROOT/../../coord" ] && [ -d "$ROOT/../../build" ]; then EDEN_TOP=$ROOT/../..; fi
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B26
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B26}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B26}
mkdir -p "$OUT" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}
PROBE=$ROOT/tools/tests/B26-probe.c
_t=host
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 -o "$OUT/B26-probe" "$PROBE" -framework Security -framework CoreFoundation
	mkdir -p "$OUT/home" "$OUT/tmp"
	rm -f "$OUT/test.keychain-db"
	HOME=$OUT/home TMPDIR=$OUT/tmp timeout 120 "$OUT/B26-probe" all "$OUT/test.keychain-db" > "$OUT/B26-probe.host.txt" 2> "$OUT/B26-probe.host.err" || echo "B26-build: host probe rc=$?" >&2
	rm -f "$OUT/test.keychain-db"
	HOME=$OUT/home TMPDIR=$OUT/tmp timeout 120 "$OUT/B26-probe" all "$OUT/test.keychain-db" > "$OUT/B26-probe.host2.txt" 2> "$OUT/B26-probe.host2.err" || echo "B26-build: host probe2 rc=$?" >&2
	if cmp -s "$OUT/B26-probe.host.txt" "$OUT/B26-probe.host2.txt"; then echo "B26-build: host runs identical"; else echo "B26-build: HOST RUNS DIFFER" >&2; diff "$OUT/B26-probe.host.txt" "$OUT/B26-probe.host2.txt" | head -n 40; fi
	cp -f "$OUT/B26-probe.host.txt" "$ROOT/tools/tests/B26-probe.host.txt"
	wc -l < "$OUT/B26-probe.host.txt"
fi
_t=eden
if want "$@"; then
	TOBJ=$OUT/tobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ" "$OUT/hostinc/Security" "$OUT/eden" "$OUT/home-eden"
	printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
	INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include"
	for f in Frameworks/Security/eden/SecEdenTrust.c Frameworks/Security/eden/SecEdenX509.c Frameworks/Security/eden/SecEdenRSA.c Frameworks/Security/eden/SecEdenEC.c Frameworks/Security/eden/SecEdenKeys.c Frameworks/Security/eden/SecEdenKeychain.c Frameworks/Security/eden/SecEdenCode.c Frameworks/Security/eden/SecEdenStubs.c Frameworks/Security/eden/SecEdenTLS.c Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/B14ccder.c Libraries/Libsystem/CommonCrypto/B14shims.c; do
		clang -O1 -w -DEDEN_BUILD $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c)-$(echo "$f" | tr '/' '_').o"
	done
	clang -O1 -w -mmacosx-version-min=10.15 $INC -DEDEN_BUILD -c "$PROBE" -o "$TOBJ/B26-probe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/B26-probe" "$TOBJ"/*.o -framework CoreFoundation -lproc
	rm -f "$OUT/test.keychain-db"
	HOME=$OUT/home-eden TMPDIR=$OUT/tmp timeout 180 "$OUT/eden/B26-probe" all "$OUT/test.keychain-db" > "$OUT/B26-probe.eden.txt" 2> "$OUT/B26-probe.eden.err" || echo "B26-build: eden probe rc=$?" >&2
	if diff -u "$OUT/B26-probe.host.txt" "$OUT/B26-probe.eden.txt" > "$OUT/B26.diff"; then echo "B26-build: host MATCH"; else echo "B26-build: host DIFF $(grep -c '^[-+][^-+]' "$OUT/B26.diff") lines (out/B26/B26.diff)"; fi
	head -n 5 "$OUT/B26-probe.eden.txt"
fi
_t=fw
if want "$@"; then
	LOCK=$COORD/buildlock
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B26-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf 'B26 %s B26-build\n' "$$" > "$LOCK/owner"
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
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B26-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B26-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	PD=$SYSROOT_DIR/usr/local/bin
	GD=$SYSROOT_DIR/usr/local/share/B26
	mkdir -p "$ISD" "$PD" "$GD"
	cp -f "$OUT/Security" "$ISD/Security"
	cp -f "$OUT/B26-probe" "$PD/B26-probe"
	cp -f "$ROOT/tools/tests/B26-gate.sh" "$PD/B26-gate.sh"
	chmod +x "$PD/B26-gate.sh"
	cp -f "$OUT/B26-probe.host.txt" "$GD/B26-probe.host.txt"
	cp -f "$OUT/B26-probe.eden.txt" "$GD/B26-probe.eden.txt"
	shasum -a 256 "$ISD/Security" "$PD/B26-probe" "$PD/B26-gate.sh" "$GD/B26-probe.host.txt" "$GD/B26-probe.eden.txt"
fi
echo "B26-build: OK SYSROOT=$SYSROOT_DIR"
