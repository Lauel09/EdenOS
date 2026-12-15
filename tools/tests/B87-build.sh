#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B87}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$MAIN/../out/B87}
OBJ=$OUT/curl-build
SRC=$ROOT/contrib/curl
PROBE=$ROOT/tools/tests/B87-probe.sh
GOLDEN=$ROOT/tools/tests/B87-golden.txt
SRVSRC=$ROOT/tools/tests/B87-httpsrv.c
SRV=$OUT/B87-httpsrv
LOG=$OUT/build.log

mkdir -p "$OUT" "$SYSROOT"
[ -d "$SDK" ] || { echo "B87-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B87-build: SKIP toolchain missing at $TC" >&2; exit 2; }
: > "$LOG"

cmake -S "$SRC" -B "$OBJ" -GNinja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/toolchains/eden-arm64.cmake" \
    -DEDEN_BUILD_DIR="$BUILD" -DEDEN_TOOLCHAIN="$TC" -DEDEN_SDKROOT="$SDK" -DEDEN_SYSROOT="$SYSROOT" \
    -DCMAKE_TRY_COMPILE_PLATFORM_VARIABLES="EDEN_BUILD_DIR;EDEN_TOOLCHAIN;EDEN_SDKROOT;EDEN_SYSROOT" \
    -DCMAKE_INSTALL_NAME_DIR=/usr/lib -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$SYSROOT/usr" \
    -DCURL_ENABLE_SSL=OFF -DCURL_USE_LIBPSL=NO -DCURL_DISABLE_LDAP=YES \
    -DUSE_LIBIDN2=OFF -DENABLE_IPV6=OFF -DCURL_ZLIB=OFF -DHAVE_LIBSOCKET=0 \
    -DENABLE_CURL_MANUAL=ON -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF \
    >>"$LOG" 2>&1 || { echo "B87-build: FAIL configure (log $LOG)" >&2; exit 1; }

$TC/usr/bin/clang -w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 \
    --sysroot="$SDK" -o "$SRV" "$SRVSRC" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B87-build: FAIL server build (log $LOG)" >&2; exit 1; }
file "$SRV" | grep -q arm64 || { echo "B87-build: FAIL server not arm64" >&2; exit 1; }

CURL=/usr/bin/curl B87_SRV="$SRV" sh "$PROBE" gen >"$OUT/host1.txt" 2>&1
CURL=/usr/bin/curl B87_SRV="$SRV" sh "$PROBE" gen >"$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" >"$OUT/host.diff"; then
	echo "B87-build: FAIL host output not deterministic" >&2
	cat "$OUT/host.diff" >&2
	exit 1
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" >"$OUT/golden.diff"; then
	echo "B87-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/golden.diff" >&2
	exit 1
fi

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B87-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B87 %s B87-build\n' "$$" > "$COORD/buildlock/owner"

ninja -C "$OBJ" -j4 >>"$LOG" 2>&1 || { echo "B87-build: FAIL ninja (log $LOG)" >&2; exit 1; }
cmake --install "$OBJ" --prefix "$SYSROOT/usr" >>"$LOG" 2>&1 || {
	echo "B87-build: FAIL install (log $LOG)" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B87"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B87-probe"
chmod 755 "$SYSROOT/usr/local/bin/B87-probe"
cp -f "$SRV" "$SYSROOT/usr/local/bin/B87-httpsrv"
chmod 755 "$SYSROOT/usr/local/bin/B87-httpsrv"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B87/B87-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B87-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/bin/curl usr/lib/libcurl.4.8.0.dylib usr/lib/libcurl.4.dylib \
    usr/local/bin/B87-probe usr/local/bin/B87-httpsrv \
    usr/local/share/B87/B87-golden.txt; do
	printf 'B87-build: staged %s sha=%s\n' "$f" \
	    "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
