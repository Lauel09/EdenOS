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
OUT=$ROOT/out/B24
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B24}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B24}
mkdir -p "$OUT" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}
LOCK=$COORD/buildlock
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
	[ "$(date +%s)" -lt "$_deadline" ] || { echo "B24-build: FAIL buildlock busy >900s" >&2; exit 1; }
	sleep 3
done
printf 'B24 %s B24-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
PROBE=$ROOT/tools/tests/B24-probe.c
init_home() {
	h=$1
	mkdir -p "$h/Library/Keychains" "$h/Library/Preferences"
	kc=$h/Library/Keychains/login.keychain-db
	if [ -s "$kc" ] && [ "$(wc -c < "$kc")" -gt 100 ] && HOME=$h security unlock-keychain -p b24test "$kc" 2>/dev/null; then
		return 0
	fi
	rm -f "$kc"
	HOME=$h security create-keychain -p b24test "$kc" 2>/dev/null || true
	HOME=$h security default-keychain -s "$kc" 2>/dev/null || true
	HOME=$h security unlock-keychain -p b24test "$kc" 2>/dev/null || true
}
_t=host
if want "$@"; then
	mkdir -p "$OUT/tmp"
	init_home "$OUT/home"
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 -o "$OUT/B24-probe" "$PROBE" -framework Security -framework CoreFoundation
	HOME=$OUT/home TMPDIR=$OUT/tmp timeout 30 "$OUT/B24-probe" > "$OUT/B24-probe.host.txt" 2> "$OUT/B24-probe.host.err" || echo "B24-build: host probe rc=$?" >&2
	cp -f "$OUT/B24-probe.host.txt" "$ROOT/tools/tests/B24-probe.host.txt"
	head -n 3 "$OUT/B24-probe.host.txt"
fi
_t=eden
if want "$@"; then
	TOBJ=$OUT/tobj
	mkdir -p "$TOBJ" "$OUT/hostinc/Security"
	printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
	INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include"
	for f in Frameworks/Security/eden/SecEdenTrust.c Frameworks/Security/eden/SecEdenX509.c Frameworks/Security/eden/SecEdenRSA.c Frameworks/Security/eden/SecEdenEC.c Frameworks/Security/eden/SecEdenKeys.c Frameworks/Security/eden/SecEdenKeychain.c Frameworks/Security/eden/SecEdenCode.c Frameworks/Security/eden/SecEdenStubs.c Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c; do
		clang -O1 -w -DEDEN_BUILD $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c).o"
	done
	clang -O1 -w -mmacosx-version-min=10.15 $INC -DEDEN_BUILD -c "$PROBE" -o "$TOBJ/B24-probe.o"
	mkdir -p "$OUT/eden" "$OUT/home-eden"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/B24-probe" "$TOBJ"/*.o -framework CoreFoundation -lproc
	HOME=$OUT/home-eden TMPDIR=$OUT/tmp timeout 60 "$OUT/eden/B24-probe" > "$OUT/B24-probe.eden.txt" 2> "$OUT/B24-probe.eden.err" || echo "B24-build: eden-on-host probe rc=$?" >&2
	head -n 3 "$OUT/B24-probe.eden.txt"
fi
_t=fw
if want "$@"; then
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
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B24-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B24-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	mkdir -p "$ISD" "$SYSROOT_DIR/usr/local/bin" "$SYSROOT_DIR/usr/local/share/B24" "$SYSROOT_DIR/etc/ssl"
	cp -f "$OUT/Security" "$ISD/Security"
	cp -f "$OUT/B24-probe" "$SYSROOT_DIR/usr/local/bin/B24-probe"
	cp -f "$ROOT/tools/tests/B24-gate.sh" "$SYSROOT_DIR/usr/local/bin/B24-gate.sh"
	chmod +x "$SYSROOT_DIR/usr/local/bin/B24-gate.sh"
	cp -f "$OUT/B24-probe.host.txt" "$SYSROOT_DIR/usr/local/share/B24/B24-probe.host.txt"
	cp -f /etc/ssl/cert.pem "$SYSROOT_DIR/etc/ssl/cert.pem"
	shasum -a 256 "$ISD/Security" "$SYSROOT_DIR/usr/local/bin/B24-probe" "$SYSROOT_DIR/usr/local/bin/B24-gate.sh" "$SYSROOT_DIR/usr/local/share/B24/B24-probe.host.txt" "$SYSROOT_DIR/etc/ssl/cert.pem"
fi
echo "B24-build: OK SYSROOT=$SYSROOT_DIR"
