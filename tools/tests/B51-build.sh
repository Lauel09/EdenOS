#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B51 build: stage the Homebrew breadth-5 probe assets into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
if [ -d "$PARENT/build/Developer" ]; then
    BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
else
    BUILD=$(CDPATH= cd -- "$PARENT/../build" && pwd -P)
fi
COORD=$PARENT/../coord
[ -d "$COORD" ] || COORD=$PARENT/coord
OUT=${B51_OUT:-$ROOT/out/B51}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Toolchains/Default.xctoolchain
HOST_SDK=${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
LANE=$(basename "$ROOT")
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
B34SYS=${B34_SYSROOT:-$BUILD/sysroot-B34}
mkdir -p "$OUT"
cd "$ROOT"

[ -d "$SDK" ] || { echo "B51-build: FAIL no SDK $SDK" >&2; exit 1; }
[ -d "$TC" ] || { echo "B51-build: FAIL no toolchain $TC" >&2; exit 1; }
[ -d "$B34SYS" ] || { echo "B51-build: FAIL no B34 sysroot $B34SYS" >&2; exit 1; }
[ -f "$HOST_SDK/usr/lib/crt1.o" ] || { echo "B51-build: FAIL no host crt1.o in $HOST_SDK" >&2; exit 1; }
mkdir -p "$SYSROOT"

echo "B51-build: B51-runas"
clang -arch arm64 -mmacosx-version-min=11.0 -O2 \
    -o "$OUT/B51-runas" "$ROOT/tools/tests/B51-runas.c" \
    || { echo "B51-build: FAIL B51-runas compile" >&2; exit 1; }

echo "B51-build: nice"
clang -arch arm64 -isysroot "$SDK" -mmacosx-version-min=10.15 -O2 -Wall -Wextra \
    -o "$OUT/nice" "$ROOT/BSD/usr.bin/nice/nice.c" \
    || { echo "B51-build: FAIL nice compile" >&2; exit 1; }

echo "B51-build: CLT substitute tree"
CLT=$OUT/clt
rm -rf "$CLT"
CBIN=$CLT/Library/Developer/CommandLineTools/usr/bin
CLIB=$CLT/Library/Developer/CommandLineTools/usr/lib
CSDK=$CLT/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
mkdir -p "$CBIN" "$CLIB/clang/17" "$CSDK/usr/lib" "$CSDK/usr/include" \
    "$CLT/opt/homebrew/opt/openssl@3/lib" "$CLT/opt/homebrew/opt/zstd/lib"
cp -f "$TC/usr/bin/clang-17" "$CBIN/clang-17"
cat > "$CBIN/clang" <<'WRAP'
#!/bin/sh
self=$0
while [ -L "$self" ]; do
	link=$(readlink "$self")
	case $link in
	/*) self=$link ;;
	*) self=$(dirname "$self")/$link ;;
	esac
done
d=$(dirname "$self")
case "$1" in
--version) "$d/clang-17" --version | sed '1s/$/ (clang-1700.0.0)/'; exit 0 ;;
-dumpmachine|-print-target-triple|--print-target-triple) exec "$d/clang-17" "$@" ;;
esac
_arch=
_min=
for a in "$@"; do
	[ "$a" = -arch ] && _arch=1
	case "$a" in
	-mmacosx-version-min=*|-macosx-version-min=*|-m*-version-min=*) _min=1 ;;
	esac
done
_extra=
[ -n "$_arch" ] || _extra="-arch $(uname -m)"
if [ -z "$_min" ]; then
	_extra="$_extra -mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-11.0}"
fi
unset MACOSX_DEPLOYMENT_TARGET
exec "$d/clang-17" $_extra "$@"
WRAP
chmod 755 "$CBIN/clang"
mkdir -p "$CLT/usr/bin"
cat > "$CLT/usr/bin/xcrun" <<'XCRUN'
#!/bin/sh
CLT=/Library/Developer/CommandLineTools
while [ $# -gt 0 ]; do
	case "$1" in
	--sdk) shift 2 ;;
	*) break ;;
	esac
done
case "$1" in
--show-sdk-path) echo "$CLT/SDKs/MacOSX.sdk"; exit 0 ;;
--show-sdk-version) sed -n 's/.*"Version" *: *"\([0-9.]*\)".*/\1/p' "$CLT/SDKs/MacOSX.sdk/SDKSettings.json" 2>/dev/null | head -1; exit 0 ;;
--find)
	shift
	t=$1
	for p in "$CLT/usr/bin/$t" "$CLT/usr/lib/$t" "$CLT/usr/libexec/$t"; do
		[ -e "$p" ] && { echo "$p"; exit 0; }
	done
	echo "xcrun: error: unable to find utility \"$t\", not a developer tool or in PATH" >&2
	exit 72
	;;
esac
t=$1
[ -n "$t" ] && shift
[ -n "$t" ] && [ -x "$CLT/usr/bin/$t" ] && exec "$CLT/usr/bin/$t" "$@"
echo "xcrun: error: unable to find utility \"$t\", not a developer tool or in PATH" >&2
exit 72
XCRUN
chmod 755 "$CLT/usr/bin/xcrun"
ln -sf /Library/Developer/CommandLineTools/usr/bin/clang "$CLT/usr/bin/clang"
cp -f "$TC/usr/bin/ld64" "$CBIN/ld64"
ln -s ld64 "$CBIN/ld"
for t in ar ranlib nm strip dsymutil; do cp -f "$TC/usr/bin/$t" "$CBIN/$t"; done
cp -R "$TC/usr/lib/clang/17/include" "$CLIB/clang/17/include"
cp -f "$TC/usr/lib/libtapi.dylib" "$CLIB/libtapi.dylib"
cp -R "$SDK/usr/include/." "$CSDK/usr/include/"
cp -f "$SDK"/usr/lib/*.tbd "$CSDK/usr/lib/"
cp -f "$SDK/usr/lib/libiconv.2.dylib" "$SDK/usr/lib/libcharset.1.dylib" "$CSDK/usr/lib/"
ln -sf libiconv.2.dylib "$CSDK/usr/lib/libiconv.dylib"
cp -f "$HOST_SDK/usr/lib/crt1.o" "$CSDK/usr/lib/crt1.o"
printf '{"Version":"26.3.1","CanonicalName":"macosx","DisplayName":"macOS 26.3"}\n' > "$CSDK/SDKSettings.json"
cp -f /opt/homebrew/opt/openssl@3/lib/libssl.3.dylib "$CLT/opt/homebrew/opt/openssl@3/lib/"
cp -f /opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib "$CLT/opt/homebrew/opt/openssl@3/lib/"
cp -f /opt/homebrew/opt/zstd/lib/libzstd.1.dylib "$CLT/opt/homebrew/opt/zstd/lib/"
CRYPTO_DEP=$(otool -L /opt/homebrew/opt/openssl@3/lib/libssl.3.dylib | awk '/libcrypto/{print $1; exit}')
if [ -n "$CRYPTO_DEP" ] && [ -e "$CRYPTO_DEP" ]; then
    mkdir -p "$CLT$(dirname "$CRYPTO_DEP")"
    cp -f "$CRYPTO_DEP" "$CLT$CRYPTO_DEP"
fi
tar czf "$OUT/B51-clt.tar.gz" -C "$CLT" .

echo "B51-build: stage into $SYSROOT"
LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B51-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B51 %s B51-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }
lock
trap unlock EXIT
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B51" "$SYSROOT/usr/local/lib" \
    "$SYSROOT/usr/bin" "$SYSROOT/usr/sbin" "$SYSROOT/usr/lib" "$SYSROOT/private/etc/ssl"
copy() {
    _src=$1
    _dst=$2
    if [ ! -e "$_src" ]; then
        if [ -e "$_dst" ]; then
            echo "B51-build: keep existing $_dst (source $_src pruned)"
            return 0
        fi
        echo "B51-build: FAIL missing $_src" >&2
        exit 1
    fi
    mkdir -p "$(dirname "$_dst")"
    cp -f "$_src" "$_dst"
}
copy "$OUT/B51-runas" "$SYSROOT/usr/local/bin/B51-runas"
copy "$OUT/nice" "$SYSROOT/usr/bin/nice"
copy "$ROOT/tools/tests/B51-probe.sh" "$SYSROOT/usr/local/bin/B51-probe.sh"
copy "$ROOT/tools/tests/B51-host.golden.txt" "$SYSROOT/usr/local/share/B51/B51-host.golden.txt"
copy "$OUT/B51-clt.tar.gz" "$SYSROOT/usr/local/share/B51/clt.tar.gz"
copy "$B34SYS/usr/local/share/B34/install.sh" "$SYSROOT/usr/local/share/B51/install.sh"
copy "$B34SYS/usr/local/share/B34/git-stage.tar" "$SYSROOT/usr/local/share/B51/git-stage.tar"
copy "$B34SYS/usr/local/bin/bash" "$SYSROOT/usr/local/bin/bash"
copy "$B34SYS/usr/local/bin/B1-netprobe" "$SYSROOT/usr/local/bin/B1-netprobe"
copy "$B34SYS/usr/local/lib/libcurl.4.dylib" "$SYSROOT/usr/local/lib/libcurl.4.dylib"
copy "$B34SYS/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib"
copy "$B34SYS/usr/local/lib/libintl.8.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib"
copy "$B34SYS/usr/lib/libexpat.1.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib"
copy "$B34SYS/usr/lib/libffi.dylib" "$SYSROOT/usr/lib/libffi.dylib"
copy "$B34SYS/usr/bin/curl" "$SYSROOT/usr/bin/curl"
copy "$B34SYS/usr/sbin/chown" "$SYSROOT/usr/sbin/chown"
copy "$B34SYS/usr/bin/chgrp" "$SYSROOT/usr/bin/chgrp"
copy "$ROOT/tools/tests/B51-git-shim.sh" "$SYSROOT/usr/bin/git"
copy "$B34SYS/private/etc/ssl/cert.pem" "$SYSROOT/private/etc/ssl/cert.pem"
chmod 755 "$SYSROOT/usr/local/bin/B51-runas" "$SYSROOT/usr/local/bin/B51-probe.sh" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/bin/git" "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp" \
    "$SYSROOT/usr/bin/nice"
unlock
trap - EXIT

shasum -a 256 "$SYSROOT/usr/local/bin/B51-runas" "$SYSROOT/usr/local/bin/B51-probe.sh" \
    "$SYSROOT/usr/bin/nice" \
    "$SYSROOT/usr/local/share/B51/B51-host.golden.txt" "$SYSROOT/usr/local/share/B51/clt.tar.gz" \
    "$SYSROOT/usr/local/share/B51/install.sh" "$SYSROOT/usr/local/share/B51/git-stage.tar" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/local/lib/libcurl.4.dylib" "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib" \
    "$SYSROOT/usr/local/lib/libintl.8.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib" \
    "$SYSROOT/usr/lib/libffi.dylib" "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" \
    "$SYSROOT/usr/bin/chgrp" "$SYSROOT/usr/bin/git" "$SYSROOT/private/etc/ssl/cert.pem"
echo "B51-build: PASS"
