#!/bin/bash
# B11 build: Homebrew installer probe assets (BASH-GATE, CANON Phase 2).
# Stages the unmodified official install.sh, the probe, a setuid-drop helper
# and the macOS /bin/bash + readlink binaries this guest does not build yet.
# arm64 only, like every build in this checkout.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(dirname "$ROOT")
[ -d "$PARENT/build" ] || PARENT=$(dirname "$PARENT")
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

echo "B11-build: B11-runas B11-fifotest"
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

lock
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B11"
install -m 755 "$OUT/B11-runas" "$SYSROOT/usr/local/bin/"
install -m 755 "$OUT/B11-fifotest" "$SYSROOT/usr/local/bin/"
install -m 755 "$ROOT/tools/tests/B11-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 644 "$OUT/install.sh" "$SYSROOT/usr/local/share/B11/install.sh"
install -m 644 "$ROOT/tools/tests/B11-probe.host.txt" "$SYSROOT/usr/local/share/B11/probe.host.txt"
install -m 755 "$BASHBUILD/bash" "$SYSROOT/usr/local/bin/bash"
install -m 755 /usr/bin/readlink "$SYSROOT/usr/local/bin/readlink"
install -m 755 /bin/cp "$SYSROOT/bin/cp"
install -m 755 /bin/mv "$SYSROOT/bin/mv"
unlock

shasum -a 256 "$SYSROOT/usr/local/bin/B11-runas" "$SYSROOT/usr/local/bin/B11-fifotest" "$SYSROOT/usr/local/bin/B11-probe.sh" \
    "$SYSROOT/usr/local/share/B11/install.sh" "$SYSROOT/usr/local/bin/bash" \
    "$SYSROOT/usr/local/bin/readlink" "$SYSROOT/bin/cp" "$SYSROOT/bin/mv"
echo "B11-build: PASS"
