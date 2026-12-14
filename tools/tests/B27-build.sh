#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
[ -d "$EDEN_TOP/coord" ] || EDEN_TOP=$ROOT/../..
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B27
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B27}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B27}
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
	[ "$(date +%s)" -lt "$_deadline" ] || { echo "B27-build: FAIL buildlock busy >900s" >&2; exit 1; }
	sleep 3
done
printf 'B27 %s B27-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
PROBE=$ROOT/tools/tests/B27-probe.c
make_fixtures() {
	mkdir -p "$OUT/fixtures" "$OUT/tmp"
	cat > "$OUT/hello.c" <<'EOF2'
#include <stdio.h>
int main(void){puts("hello");return 0;}
EOF2
	printf '%s' '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "https://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>com.apple.security.cs.debugger</key><true/><key>com.apple.security.get-task-allow</key><true/><key>com.example.B27.boolfalse</key><false/><key>com.example.B27.number</key><integer>7</integer><key>com.example.B27.string</key><string>hello-ent</string></dict></plist>' > "$OUT/entitlements.plist"
	printf '\0' >> "$OUT/entitlements.plist"
	printf '%s' '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "https://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>com.apple.security.get-task-allow</key><true/></dict></plist>' > "$OUT/entitlements-probe.plist"
	printf '\0' >> "$OUT/entitlements-probe.plist"
	printf 'designated => identifier "com.example.B27" and cdhash H"0123456789abcdef0123456789abcdef01234567"\n' > "$OUT/req.txt"
	for n in adhoc adhoc-ent adhoc-req adhoc-runtime unsigned fat-arm fat-x86; do
		clang -O1 -o "$OUT/fixtures/$n" "$OUT/hello.c"
	done
	clang -O1 -arch x86_64 -o "$OUT/fixtures/fat-x86" "$OUT/hello.c"
	codesign -f -s - -i com.example.B27 "$OUT/fixtures/adhoc"
	codesign -f -s - -i com.example.B27-probe --entitlements "$OUT/entitlements.plist" "$OUT/fixtures/adhoc-ent"
	codesign -f -s - -i com.example.B27 --requirements "$OUT/req.txt" "$OUT/fixtures/adhoc-req"
	codesign -f -s - -i com.example.B27 --options runtime "$OUT/fixtures/adhoc-runtime"
	codesign --remove-signature "$OUT/fixtures/unsigned" 2>/dev/null || true
	lipo -create -output "$OUT/fixtures/fat" "$OUT/fixtures/fat-arm" "$OUT/fixtures/fat-x86"
	codesign -f -s - -i com.example.B27 "$OUT/fixtures/fat"
	rm -f "$OUT/fixtures/fat-arm" "$OUT/fixtures/fat-x86"
	cp /bin/ls "$OUT/fixtures/apple"
	printf 'not a mach-o\n' > "$OUT/fixtures/text"
}
build_probe_host() {
	clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 -o "$OUT/B27-probe" "$PROBE" -framework Security -framework CoreFoundation
	codesign -f -s - -i com.example.B27-probe --entitlements "$OUT/entitlements-probe.plist" "$OUT/B27-probe"
}
_t=host
if want "$@"; then
	make_fixtures
	build_probe_host
	mkdir -p "$OUT/home" "$OUT/tmp"
	HOME=$OUT/home TMPDIR=$OUT/tmp "$OUT/B27-probe" "$OUT/fixtures" > "$OUT/B27-probe.host.txt" 2> "$OUT/B27-probe.host.err" || echo "B27-build: host probe rc=$?" >&2
	cp "$OUT/B27-probe.host.txt" "$ROOT/tools/tests/B27-probe.host.txt"
	head -n 3 "$OUT/B27-probe.host.txt"
fi
_t=eden
if want "$@"; then
	[ -d "$OUT/fixtures" ] || make_fixtures
	TOBJ=$OUT/tobj
	mkdir -p "$TOBJ" "$OUT/hostinc/Security" "$OUT/home-eden" "$OUT/tmp"
	printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
	INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include"
	for f in Frameworks/Security/eden/SecEdenTrust.c Frameworks/Security/eden/SecEdenX509.c Frameworks/Security/eden/SecEdenRSA.c Frameworks/Security/eden/SecEdenEC.c Frameworks/Security/eden/SecEdenKeys.c Frameworks/Security/eden/SecEdenKeychain.c Frameworks/Security/eden/SecEdenCode.c Frameworks/Security/eden/SecEdenStubs.c Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c; do
		clang -O1 -w -DEDEN_BUILD $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c).o"
	done
	clang -O1 -w -mmacosx-version-min=10.15 $INC -DEDEN_BUILD -c "$PROBE" -o "$TOBJ/B27-probe.o"
	mkdir -p "$OUT/eden"
	clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/B27-probe" "$TOBJ"/*.o -framework CoreFoundation -lproc
	codesign -f -s - -i com.example.B27-probe --entitlements "$OUT/entitlements-probe.plist" "$OUT/eden/B27-probe"
	HOME=$OUT/home-eden TMPDIR=$OUT/tmp "$OUT/eden/B27-probe" "$OUT/fixtures" > "$OUT/B27-probe.eden.txt" 2> "$OUT/B27-probe.eden.err" || echo "B27-build: eden probe rc=$?" >&2
	head -n 3 "$OUT/B27-probe.eden.txt"
fi
_t=fw
if want "$@"; then
	[ -f "$OUT/B27-probe" ] || build_probe_host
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
	( env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/Security" STATIC_CFLAGS="-I$OUT/sdkinc" Security ) || { echo "B27-build: Security rc=$?" >&2; exit 1; }
	FWOBJ=$ROOT/Frameworks/Security/Security.framework/Versions/A/Security
	[ -f "$FWOBJ" ] || { echo "B27-build: missing $FWOBJ" >&2; exit 1; }
	cp -f "$FWOBJ" "$OUT/Security"
	rm -rf "$ROOT/Frameworks/Security/Security.framework" "$ROOT/Frameworks/Security/libSecurity.a"
	rm -f "$ROOT"/Frameworks/Security/eden/*.o
	ISD=$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A
	mkdir -p "$ISD" "$SYSROOT_DIR/usr/local/bin" "$SYSROOT_DIR/usr/local/share/B27/fixtures"
	cp -f "$OUT/Security" "$ISD/Security"
	cp -f "$OUT/B27-probe" "$SYSROOT_DIR/usr/local/bin/B27-probe"
	cp -f "$ROOT/tools/tests/B27-gate.sh" "$SYSROOT_DIR/usr/local/bin/B27-gate.sh"
	chmod +x "$SYSROOT_DIR/usr/local/bin/B27-gate.sh"
	cp -f "$OUT/B27-probe.host.txt" "$SYSROOT_DIR/usr/local/share/B27/B27-probe.host.txt"
	cp -f "$OUT"/fixtures/* "$SYSROOT_DIR/usr/local/share/B27/fixtures/"
	if [ -f "$BUILD/sysroot-B26/etc/ssl/cert.pem" ]; then
		mkdir -p "$SYSROOT_DIR/etc/ssl"
		cp -f "$BUILD/sysroot-B26/etc/ssl/cert.pem" "$SYSROOT_DIR/etc/ssl/cert.pem"
	fi
	shasum -a 256 "$ISD/Security" "$SYSROOT_DIR/usr/local/bin/B27-probe" "$SYSROOT_DIR/usr/local/bin/B27-gate.sh" "$SYSROOT_DIR/usr/local/share/B27/B27-probe.host.txt" "$SYSROOT_DIR/usr/local/share/B27/fixtures/"* | head -n 20
fi
echo "B27-build: OK SYSROOT=$SYSROOT_DIR"
