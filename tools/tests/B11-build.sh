#!/bin/bash
# B11 build: Homebrew installer probe assets (BASH-GATE, CANON Phase 2).
# Stages the unmodified official install.sh, the probe, a setuid-drop helper
# and the macOS /bin/bash + readlink binaries this guest does not build yet.
# arm64 only, like every build in this checkout.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
COORD=$PARENT/coord
OUT=$ROOT/out/B11
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE=$(basename "$ROOT")
if [ -d "$BUILD/sysroot-$LANE" ]; then
    SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
    AOBJDIR=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-$LANE}
else
    SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-arm64}
    AOBJDIR=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj}
fi
INSTALL_SHA=1a3e980f037257256f665a6dd3a67091d6f760e62459ea73c1bbd2e454c6530b
mkdir -p "$OUT"
cd "$ROOT"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
set --
export SUBDIR=""
export TARGET_ARCH=arm64
for v in $VARS; do
    val=$(env -u SUBDIR bmake TARGET_ARCH=arm64 ROOT_BINARY_DIR="$BUILD" OBJTOP="$BUILD" -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
export "$@"
export RAVYN_SDKROOT=$SDK SYSROOT_DIR=$SYSROOT
export AOBJDIR
export MAKEOBJDIR='${AOBJDIR}${.CURDIR}'
export MAKESYSPATH=$ROOT/BSD/share/mk
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64" AR="$TOOLS/ar"
mkdir -p "$AOBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TOOLS/clang" > "$AOBJDIR/tools/clang-arm64"
chmod +x "$AOBJDIR/tools/clang-arm64"
CC="$AOBJDIR/tools/clang-arm64"
export CC
unset MACOSX_DEPLOYMENT_TARGET

LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B11-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B11 %s B11-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }

if [ ! -f "$OUT/install.sh" ] || ! shasum -a 256 "$OUT/install.sh" | grep -q "^$INSTALL_SHA"; then
    curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh -o "$OUT/install.sh.new" \
        || { echo "B11-build: FAIL install.sh download" >&2; exit 1; }
    mv "$OUT/install.sh.new" "$OUT/install.sh"
fi
if ! shasum -a 256 "$OUT/install.sh" | grep -q "^$INSTALL_SHA"; then
    echo "B11-build: FAIL install.sh sha changed: $(shasum -a 256 "$OUT/install.sh")" >&2
    echo "B11-build: update INSTALL_SHA to pin the new official script" >&2
    exit 1
fi

echo "B11-build: B11-runas B11-fifotest B11-bt"
"$CC" --sysroot="$SDK" -arch arm64 -mmacosx-version-min="$MACOS_VERSION_MIN" -O2 \
    -o "$OUT/B11-bt.dylib" -dynamiclib "$ROOT/tools/tests/B11-bt.c" -lobjc \
    || { echo "B11-build: FAIL B11-bt compile" >&2; exit 1; }
"$CC" --sysroot="$SDK" -arch arm64 -mmacosx-version-min="$MACOS_VERSION_MIN" -O2 \
    -o "$OUT/B11-runas" "$ROOT/tools/tests/B11-runas.c" \
    || { echo "B11-build: FAIL B11-runas compile" >&2; exit 1; }
"$CC" --sysroot="$SDK" -arch arm64 -mmacosx-version-min="$MACOS_VERSION_MIN" -O2 \
    -o "$OUT/B11-fifotest" "$ROOT/tools/tests/B11-fifotest.c" \
    || { echo "B11-build: FAIL B11-fifotest compile" >&2; exit 1; }

build_tool() {
    _rel=$1
    lock
    bmake -C "$ROOT/$_rel" -j2 all || { unlock; echo "B11-build: FAIL $_rel" >&2; exit 1; }
    unlock
}
echo "B11-build: mktemp chown (Homebrew needs both; not in the world SUBDIR yet)"
if [ ! -x "$SYSROOT/usr/bin/mktemp" ]; then
    build_tool BSD/usr.bin/mktemp
fi
if [ ! -x "$SYSROOT/usr/sbin/chown" ]; then
    build_tool BSD/usr.bin/chown
    lock
    mkdir -p "$SYSROOT/usr/bin"
    cp -f "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp"
    unlock
fi

echo "B11-build: GNU bash 5.2 (dev_fd process substitution: kernel FDESC)"
BASHBUILD=$OUT/bash-build-devfd
BASH_CFLAGS="--sysroot=$SDK -arch arm64 -mmacosx-version-min=$MACOS_VERSION_MIN -O2 -Wno-error"
if [ ! -x "$BASHBUILD/bash" ]; then
    mkdir -p "$BASHBUILD"
    (
        cd "$BASHBUILD" || exit 1
        CFLAGS="$BASH_CFLAGS" \
        CPPFLAGS="--sysroot=$SDK -arch arm64 -mmacosx-version-min=$MACOS_VERSION_MIN" \
        LDFLAGS="--sysroot=$SDK -arch arm64 -mmacosx-version-min=$MACOS_VERSION_MIN" \
        bash_cv_dev_fd=standard ac_cv_func_strchrnul=no \
            "$ROOT/GNU/bin/bash/configure" --without-bash-malloc --disable-nls
        make -C lib/termcap -j2 CFLAGS="$BASH_CFLAGS -Wno-implicit-function-declaration -DPC=termcap_PC" libtermcap.a || exit 1
        make -j2 CFLAGS="$BASH_CFLAGS -Wno-implicit-function-declaration" || exit 1
    ) > "$OUT/bash-build.log" 2>&1 || { echo "B11-build: FAIL GNU bash (see $OUT/bash-build.log)" >&2; exit 1; }
fi
"$BASHBUILD/bash" -c 'p=<(echo x); case $p in /dev/fd/*) echo devfd-ok;; *) exit 1;; esac; cat < <(echo psub-ok)' > "$OUT/bash-psub.txt" 2>&1 \
    || { echo "B11-build: FAIL bash process substitution self-test: $(cat "$OUT/bash-psub.txt")" >&2; exit 1; }
grep -q '^psub-ok$' "$OUT/bash-psub.txt" && grep -q '^devfd-ok$' "$OUT/bash-psub.txt" \
    || { echo "B11-build: FAIL bash process substitution output: $(cat "$OUT/bash-psub.txt")" >&2; exit 1; }

echo "B11-build: libcurl (SecureTransport; git https needs it, no libcurl in the world)"
CURLSRC=$OUT/curl-src
rm -rf "$CURLSRC" "$OUT/curl-build"
mkdir -p "$CURLSRC" "$OUT/curl-build"
cp -R "$ROOT/contrib/curl/." "$CURLSRC/"
python3 - "$CURLSRC/lib/vtls/sectransp.c" <<'PYEOF'
import sys
p = sys.argv[1]
s = open(p).read()
pairs = [
  ("SSLCipherSuite *all_ciphers = NULL, *allowed_ciphers = NULL;",
   "uint32_t *all_ciphers = NULL, *allowed_ciphers = NULL;"),
  ("sizeof(SSLCipherSuite)", "sizeof(uint32_t)"),
  ("SSLCipherSuite selected_ciphers[NUM_OF_CIPHERS];",
   "uint32_t selected_ciphers[NUM_OF_CIPHERS];"),
  ("SSLCipherSuite cipher;", "uint32_t cipher;"),
  ("SSLGetSupportedCiphers(ssl_ctx, all_ciphers,",
   "SSLGetSupportedCiphers(ssl_ctx, (SSLCipherSuite *)all_ciphers,"),
  ("SSLSetEnabledCiphers(ssl_ctx, allowed_ciphers,",
   "SSLSetEnabledCiphers(ssl_ctx, (SSLCipherSuite *)allowed_ciphers,"),
  ("SSLSetEnabledCiphers(ssl_ctx, selected_ciphers, ciphers_count);",
   "SSLSetEnabledCiphers(ssl_ctx, (SSLCipherSuite *)selected_ciphers, ciphers_count);"),
  ("SSLGetNegotiatedCipher(backend->ssl_ctx, &cipher);",
   "SSLGetNegotiatedCipher(backend->ssl_ctx, (SSLCipherSuite *)&cipher);"),
]
for old, new in pairs:
    if s.count(old) < 1:
        sys.exit("B11-build: cipher patch anchor missing: " + old)
    s = s.replace(old, new)
open(p, "w").write(s)
PYEOF
CURLBUILD=$OUT/curl-build
(
    cd "$CURLBUILD" || exit 1
    CURL_LDFLAGS="-framework CoreFoundation -framework CoreServices -framework Security"
    if [ ! -f Makefile ]; then
        env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS -u MACOSX_DEPLOYMENT_TARGET \
            "$CURLSRC/configure" \
            --with-secure-transport --disable-ldap --disable-ldaps --disable-ipv6 \
            --without-libidn2 --without-nghttp2 --without-brotli --without-zstd \
            --without-libpsl --without-libssh2 --without-gssapi \
            --disable-static --enable-shared --prefix="$CURLBUILD/inst"
    fi
    # drop only SystemConfiguration (absent in ravynOS), keep CF/CoreServices
    rm -f lib/.libs/libcurl.4.dylib lib/libcurl.la
    env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS make -j2 -C lib LDFLAGS="$CURL_LDFLAGS" || exit 1
    install_name_tool -id /usr/local/lib/libcurl.4.dylib lib/.libs/libcurl.4.dylib || exit 1
    if otool -L lib/.libs/libcurl.4.dylib | grep -q SystemConfiguration; then exit 1; fi
    env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS make -j2 -C src LDFLAGS="$CURL_LDFLAGS" || exit 1
) > "$OUT/curl-build.log" 2>&1 || { echo "B11-build: FAIL libcurl (see $OUT/curl-build.log)" >&2; exit 1; }
if nm -m "$CURLBUILD/lib/.libs/libcurl.4.dylib" | grep 'CFConstantString' | grep -q 'dynamically looked up'; then
    echo "B11-build: FAIL libcurl still has flat CF reference" >&2; exit 1
fi

echo "B11-build: libexpat (git-remote-https needs /usr/lib/libexpat.1.dylib)"
EXPATBUILD=$OUT/expat-build
if [ ! -f "$EXPATBUILD/libexpat.1.dylib" ]; then
    rm -rf "$EXPATBUILD"
    (
        env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS -u MACOSX_DEPLOYMENT_TARGET \
            cmake -S "$ROOT/contrib/expat" -B "$EXPATBUILD" \
            -DCMAKE_BUILD_TYPE=Release -DEXPAT_BUILD_DOCS=OFF \
            -DEXPAT_BUILD_EXAMPLES=OFF -DEXPAT_BUILD_TESTS=OFF \
            -DEXPAT_BUILD_TOOLS=OFF -DEXPAT_SHARED_LIBS=OFF
        env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS cmake --build "$EXPATBUILD" -j2
        env -u CC -u CFLAGS -u CPPFLAGS -u LDFLAGS clang -dynamiclib \
            -install_name /usr/lib/libexpat.1.dylib -Wl,-all_load \
            "$EXPATBUILD/libexpat.a" -o "$EXPATBUILD/libexpat.1.dylib"
    ) > "$OUT/expat-build.log" 2>&1 || { echo "B11-build: FAIL libexpat (see $OUT/expat-build.log)" >&2; exit 1; }
fi

echo "B11-build: git stage (Homebrew git + our libcurl, pcre2, intl)"
GITSRC=/opt/homebrew/Cellar/git/2.56.1
GITSTAGE=$OUT/git-stage
rm -rf "$GITSTAGE" "$OUT/git-libs"
mkdir -p "$GITSTAGE/bin" "$GITSTAGE/libexec" "$GITSTAGE/share/git-core" "$OUT/git-libs"
cp "$GITSRC/bin/git" "$GITSTAGE/bin/git"
cp -R "$GITSRC/libexec/git-core" "$GITSTAGE/libexec/git-core"
cp -R "$GITSRC/share/git-core/templates" "$GITSTAGE/share/git-core/templates"
cp /opt/homebrew/opt/pcre2/lib/libpcre2-8.0.dylib /opt/homebrew/opt/gettext/lib/libintl.8.dylib "$OUT/git-libs/"
cp "$CURLBUILD/lib/.libs/libcurl.4.dylib" "$OUT/git-libs/libcurl.4.dylib"
for f in "$GITSTAGE/bin/git" "$GITSTAGE/libexec/git-core"/*; do
    [ -f "$f" ] && [ ! -L "$f" ] || continue
    install_name_tool -change /opt/homebrew/opt/pcre2/lib/libpcre2-8.0.dylib /usr/local/lib/libpcre2-8.0.dylib "$f" 2>/dev/null || :
    install_name_tool -change /opt/homebrew/opt/gettext/lib/libintl.8.dylib /usr/local/lib/libintl.8.dylib "$f" 2>/dev/null || :
    install_name_tool -change /opt/homebrew/opt/curl/lib/libcurl.4.dylib /usr/local/lib/libcurl.4.dylib "$f" 2>/dev/null || :
done
find "$GITSTAGE" -exec touch -h -t 202001010000 {} +
tar cf "$OUT/git-stage.tar" -C "$GITSTAGE" .

lock
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B11" "$SYSROOT/usr/local/lib"
install -m 755 "$OUT/B11-runas" "$SYSROOT/usr/local/bin/"
install -m 755 "$OUT/B11-fifotest" "$SYSROOT/usr/local/bin/"
install -m 755 "$ROOT/tools/tests/B11-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 644 "$OUT/install.sh" "$SYSROOT/usr/local/share/B11/install.sh"
install -m 644 "$ROOT/tools/tests/B11-probe.host.txt" "$SYSROOT/usr/local/share/B11/probe.host.txt"
install -m 755 "$BASHBUILD/bash" "$SYSROOT/usr/local/bin/bash"
install -m 755 /usr/bin/readlink "$SYSROOT/usr/local/bin/readlink"
install -m 755 /bin/cp "$SYSROOT/bin/cp"
install -m 755 /bin/mv "$SYSROOT/bin/mv"
# The installer's own preflight needs git, chown and a CA bundle; the
# baseline has none. git = Homebrew git unpacked by the probe to /tmp/b11-git.
mkdir -p "$SYSROOT/usr/bin" "$SYSROOT/usr/sbin" "$SYSROOT/usr/lib" "$SYSROOT/etc/ssl" "$SYSROOT/private/etc/ssl"
install -m 755 "$EXPATBUILD/libexpat.1.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib"
install -m 755 "$ROOT/tools/tests/B11-git-shim.sh" "$SYSROOT/usr/bin/git"
install -m 644 "$OUT/git-stage.tar" "$SYSROOT/usr/local/share/B11/git-stage.tar"
install -m 755 "$OUT/git-libs/libcurl.4.dylib" "$OUT/git-libs/libpcre2-8.0.dylib" "$OUT/git-libs/libintl.8.dylib" "$SYSROOT/usr/local/lib/"
install -m 755 "$OUT/B11-bt.dylib" "$SYSROOT/usr/local/lib/libb11bt.dylib"
install -m 755 "$CURLBUILD/src/.libs/curl" "$SYSROOT/usr/bin/curl"
install -m 755 /usr/sbin/chown "$SYSROOT/usr/sbin/chown"
install -m 755 /usr/sbin/chown "$SYSROOT/usr/bin/chgrp"
install -m 644 /etc/ssl/cert.pem "$SYSROOT/private/etc/ssl/cert.pem"
install -m 644 /etc/ssl/cert.pem "$SYSROOT/etc/ssl/cert.pem"
unlock

shasum -a 256 "$SYSROOT/usr/local/bin/B11-runas" "$SYSROOT/usr/local/bin/B11-fifotest" "$SYSROOT/usr/local/bin/B11-probe.sh" \
    "$SYSROOT/usr/local/share/B11/install.sh" "$SYSROOT/usr/local/share/B11/probe.host.txt" "$SYSROOT/usr/local/share/B11/git-stage.tar" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/readlink" "$SYSROOT/usr/local/lib/libcurl.4.dylib" \
    "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib" \
    "$SYSROOT/bin/cp" "$SYSROOT/bin/mv" "$SYSROOT/usr/bin/git" "$SYSROOT/usr/bin/curl" \
    "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp" "$SYSROOT/usr/lib/libexpat.1.dylib" \
    "$SYSROOT/private/etc/ssl/cert.pem"
echo "B11-build: PASS"
