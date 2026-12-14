#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B39 build: stage the Homebrew breadth-3 probe assets into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
COORD=$PARENT/coord
OUT=${B39_OUT:-$ROOT/out/B39}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE=$(basename "$ROOT")
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
B34SYS=${B34_SYSROOT:-$BUILD/sysroot-B34}
mkdir -p "$OUT"
cd "$ROOT"

[ -d "$SDK" ] || { echo "B39-build: FAIL no SDK $SDK" >&2; exit 1; }
[ -d "$SYSROOT" ] || { echo "B39-build: FAIL no sysroot $SYSROOT" >&2; exit 1; }
[ -d "$B34SYS" ] || { echo "B39-build: FAIL no B34 sysroot $B34SYS" >&2; exit 1; }

LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B39-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B39 %s B39-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }

echo "B39-build: SDK headers tar"
tar -C "$SDK/usr" -cf "$OUT/sdk-headers.tar" include
echo "B39-build: B39-runas"
clang --sysroot="$SDK" -arch arm64 -mmacosx-version-min=11.0 -O2 \
    -o "$OUT/B39-runas" "$ROOT/tools/tests/B39-runas.c" \
    || { echo "B39-build: FAIL B39-runas compile" >&2; exit 1; }

echo "B39-build: stage into $SYSROOT"
lock
trap unlock EXIT
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B39" "$SYSROOT/usr/local/lib" \
    "$SYSROOT/usr/bin" "$SYSROOT/usr/sbin" "$SYSROOT/usr/lib" "$SYSROOT/private/etc/ssl"
copy() {
    _src=$1
    _dst=$2
    if [ ! -e "$_src" ]; then
        if [ -e "$_dst" ]; then
            echo "B39-build: keep existing $_dst (source $_src pruned)"
            return 0
        fi
        echo "B39-build: FAIL missing $_src" >&2
        exit 1
    fi
    mkdir -p "$(dirname "$_dst")"
    cp -f "$_src" "$_dst"
}
copy "$OUT/B39-runas" "$SYSROOT/usr/local/bin/B39-runas"
copy "$ROOT/tools/tests/B39-probe.sh" "$SYSROOT/usr/local/bin/B39-probe.sh"
copy "$OUT/sdk-headers.tar" "$SYSROOT/usr/local/share/B39/sdk-headers.tar"
copy "$B34SYS/usr/local/share/B34/install.sh" "$SYSROOT/usr/local/share/B39/install.sh"
copy "$B34SYS/usr/local/share/B34/git-stage.tar" "$SYSROOT/usr/local/share/B39/git-stage.tar"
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
copy "$ROOT/tools/tests/B39-git-shim.sh" "$SYSROOT/usr/bin/git"
copy "$B34SYS/private/etc/ssl/cert.pem" "$SYSROOT/private/etc/ssl/cert.pem"
chmod 755 "$SYSROOT/usr/local/bin/B39-runas" "$SYSROOT/usr/local/bin/B39-probe.sh" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/bin/git" "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp"
unlock
trap - EXIT

shasum -a 256 "$SYSROOT/usr/local/bin/B39-runas" "$SYSROOT/usr/local/bin/B39-probe.sh" \
    "$SYSROOT/usr/local/share/B39/sdk-headers.tar" "$SYSROOT/usr/local/share/B39/install.sh" \
    "$SYSROOT/usr/local/share/B39/git-stage.tar" "$SYSROOT/usr/local/bin/bash" \
    "$SYSROOT/usr/local/bin/B1-netprobe" "$SYSROOT/usr/local/lib/libcurl.4.dylib" \
    "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib" \
    "$SYSROOT/usr/lib/libexpat.1.dylib" "$SYSROOT/usr/lib/libffi.dylib" \
    "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp" \
    "$SYSROOT/usr/bin/git" "$SYSROOT/private/etc/ssl/cert.pem"
echo "B39-build: PASS"
