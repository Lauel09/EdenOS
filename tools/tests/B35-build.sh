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
OUT=$ROOT/out/B35
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B35}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B35}
mkdir -p "$OUT" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}
PROBE=$ROOT/tools/tests/B35-probe.c
_t=host
if want "$@"; then
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 -I "$ROOT/tools/tests" -o "$OUT/B35-probe-host" "$PROBE" -framework Security -framework CoreFoundation
	timeout 120 "$OUT/B35-probe-host" all > "$OUT/B35-probe.host.txt" 2> "$OUT/B35-probe.host.err" || echo "B35-build: host probe rc=$?" >&2
	timeout 120 "$OUT/B35-probe-host" all > "$OUT/B35-probe.host2.txt" 2> "$OUT/B35-probe.host2.err" || echo "B35-build: host probe2 rc=$?" >&2
	if cmp -s "$OUT/B35-probe.host.txt" "$OUT/B35-probe.host2.txt"; then echo "B35-build: host runs identical"; else echo "B35-build: HOST RUNS DIFFER" >&2; diff "$OUT/B35-probe.host.txt" "$OUT/B35-probe.host2.txt" | head -n 40; fi
	cp -f "$OUT/B35-probe.host.txt" "$ROOT/tools/tests/B35-probe.host.txt"
	wc -l < "$OUT/B35-probe.host.txt"
fi
_t=eden
if want "$@"; then
	TOBJ=$OUT/tobj
	rm -rf "$TOBJ"
	mkdir -p "$TOBJ" "$OUT/hostinc/Security" "$OUT/eden" "$OUT/home-eden" "$OUT/tmp"
	printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
	INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include -I$ROOT/tools/tests"
	for f in Frameworks/Security/eden/SecEdenTrust.c Frameworks/Security/eden/SecEdenX509.c Frameworks/Security/eden/SecEdenRSA.c Frameworks/Security/eden/SecEdenEC.c Frameworks/Security/eden/SecEdenKeys.c Frameworks/Security/eden/SecEdenKeychain.c Frameworks/Security/eden/SecEdenCode.c Frameworks/Security/eden/SecEdenStubs.c Frameworks/Security/eden/SecEdenTLS.c Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/B14ccder.c Libraries/Libsystem/CommonCrypto/B14shims.c; do
		clang -O1 -w -DEDEN_BUILD $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c)-$(echo "$f" | tr '/' '_').o"
	done
	clang -O1 -w -mmacosx-version-min=10.15 $INC -DEDEN_BUILD -c "$PROBE" -o "$TOBJ/B35-probe.o"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/B35-probe" "$TOBJ"/*.o -framework CoreFoundation -lproc
	HOME=$OUT/home-eden TMPDIR=$OUT/tmp timeout 180 "$OUT/eden/B35-probe" all > "$OUT/B35-probe.eden.txt" 2> "$OUT/B35-probe.eden.err" || echo "B35-build: eden probe rc=$?" >&2
	if diff -u "$OUT/B35-probe.host.txt" "$OUT/B35-probe.eden.txt" > "$OUT/B35.diff"; then echo "B35-build: host MATCH"; else echo "B35-build: host DIFF $(grep -c '^[-+][^-+]' "$OUT/B35.diff") lines (out/B35/B35.diff)"; fi
	head -n 5 "$OUT/B35-probe.eden.txt"
fi
_t=fw
if want "$@"; then
	LOCK=$COORD/buildlock
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B35-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf 'B35 %s B35-build\n' "$$" > "$LOCK/owner"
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
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B35-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B35-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	PD=$SYSROOT_DIR/usr/local/bin
	GD=$SYSROOT_DIR/usr/local/share/B35
	mkdir -p "$ISD" "$PD" "$GD"
	cp -f "$OUT/Security" "$ISD/Security"
	cp -f "$OUT/B35-probe-host" "$PD/B35-probe"
	cp -f "$ROOT/tools/tests/B35-gate.sh" "$PD/B35-gate.sh"
	chmod +x "$PD/B35-gate.sh"
	cp -f "$OUT/B35-probe.host.txt" "$GD/B35-probe.host.txt"
	cp -f "$OUT/B35-probe.eden.txt" "$GD/B35-probe.eden.txt"
	if [ -f /etc/ssl/cert.pem ]; then mkdir -p "$SYSROOT_DIR/etc/ssl"; cp -f /etc/ssl/cert.pem "$SYSROOT_DIR/etc/ssl/cert.pem"; fi
	shasum -a 256 "$ISD/Security" "$PD/B35-probe" "$PD/B35-gate.sh" "$GD/B35-probe.host.txt" "$GD/B35-probe.eden.txt"
fi
echo "B35-build: OK SYSROOT=$SYSROOT_DIR"
