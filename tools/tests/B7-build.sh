#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B7
cd "$ROOT" || exit 1
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "B7-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B7-build: SKIP toolchain clang missing" >&2; exit 2; }

_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR PROD_VERSION PROD_FAMILY DEVEL \
DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH \
LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR \
DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET OPSYS MACHINE \
BuildArch CpuArch TARGET_TRIPLE SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR

export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export TARGET_ARCH=arm64
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

mkdir -p "$MAKEOBJDIRPREFIX$ROOT/contrib/curl"
echo "B7-build: curl + libcurl (arm64)"
bmake -C "$ROOT/contrib/curl" "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" \
    RAVYN_SDKROOT="$SDK" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" -j4 all \
    || { echo "B7-build: FAIL curl build" >&2; exit 1; }
BUILDDIR="$MAKEOBJDIRPREFIX$ROOT/contrib/curl/cmake-build"
CURLBIN="$BUILDDIR/src/curl"
LIBCURL="$BUILDDIR/lib/libcurl.4.dylib"
[ -x "$CURLBIN" ] && [ -f "$LIBCURL" ] || { echo "B7-build: FAIL curl artifacts missing" >&2; exit 1; }

xcrun clang -O2 -o "$OUT/B7-httpd.host" "$ROOT/tools/tests/B7-httpd.c" \
    || { echo "B7-build: FAIL host httpd compile" >&2; exit 1; }
B7_HOST_DYLD_LIB="$BUILDDIR/lib" CURL="$CURLBIN" B7_HTTPD="$OUT/B7-httpd.host" \
    sh "$ROOT/tools/tests/B7-curl-probe.sh" > "$OUT/B7-curl-probe.host.txt"
if [ -f "$ROOT/tools/tests/B7-curl-probe.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B7-curl-probe.host.txt" "$OUT/B7-curl-probe.host.txt" \
        || echo "B7-build: WARN host reference changed (out/B7/B7-curl-probe.host.txt)" >&2
else
    cp "$OUT/B7-curl-probe.host.txt" "$ROOT/tools/tests/B7-curl-probe.host.txt"
fi
GIT=/Library/Developer/CommandLineTools/usr/libexec/git-core/git \
    sh "$ROOT/tools/tests/B7-git-probe.sh" > "$OUT/B7-git-probe.host.txt"
if [ -f "$ROOT/tools/tests/B7-git-probe.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B7-git-probe.host.txt" "$OUT/B7-git-probe.host.txt" \
        || echo "B7-build: WARN git host reference changed (out/B7/B7-git-probe.host.txt)" >&2
else
    cp "$OUT/B7/B7-git-probe.host.txt" "$ROOT/tools/tests/B7-git-probe.host.txt"
fi

"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -arch arm64 \
    -mmacosx-version-min=10.15 -O2 -o "$OUT/B7-httpd" "$ROOT/tools/tests/B7-httpd.c" \
    || { echo "B7-build: FAIL guest httpd compile" >&2; exit 1; }

tar -cf "$OUT/B7-git-stage.tar" -C / \
    Library/Developer/CommandLineTools/usr/libexec/git-core \
    Library/Developer/CommandLineTools/usr/share/git-core

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B7-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'B7 %s B7-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

DESTDIR="$SYSROOT" cmake --install "$BUILDDIR" --prefix=/usr \
    || { echo "B7-build: FAIL libcurl install" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B7"
install -m 755 "$ROOT/tools/tests/B7-curl-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 755 "$ROOT/tools/tests/B7-git-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 755 "$OUT/B7-httpd" "$SYSROOT/usr/local/bin/B7-httpd"
install -m 644 "$ROOT/tools/tests/B7-curl-probe.host.txt" "$SYSROOT/usr/local/share/B7/curl-probe.host.txt"
install -m 644 "$ROOT/tools/tests/B7-git-probe.host.txt" "$SYSROOT/usr/local/share/B7/git-probe.host.txt"
install -m 644 "$OUT/B7-git-stage.tar" "$SYSROOT/usr/local/share/B7/B7-git-stage.tar"
cp /usr/bin/curl "$SYSROOT/usr/local/bin/curl-apple"
mkdir -p "$SYSROOT/usr/bin"
cp /Library/Developer/CommandLineTools/usr/libexec/git-core/git "$SYSROOT/usr/bin/git"
shasum -a 256 "$SYSROOT/usr/lib/libcurl.4.dylib" "$SYSROOT/usr/bin/curl" \
    "$SYSROOT/usr/local/bin/B7-httpd" "$SYSROOT/usr/local/bin/B7-curl-probe.sh"
echo "B7-build: PASS"
