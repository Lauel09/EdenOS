#!/bin/bash
# B8 build: FSEvents framework, libsystem_trace os_log SPIs, libsystem_c
# _os_crash_msg, libexpat.1.dylib, and the probes for the git/curl HTTPS
# BREW-GATE.  arm64 only, like every build in this checkout.
# Usage: tools/tests/B8-build.sh [--no-probes]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd)
COORD=$ROOT/../coord
OUT=$ROOT/out/B8
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
AOBJDIR=$BUILD/out/arm64-obj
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
    val=$(env -u SUBDIR bmake TARGET_ARCH=arm64 -V "$v" 2>/dev/null || true)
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
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TOOLS/clang++" > "$AOBJDIR/tools/clang++-arm64"
chmod +x "$AOBJDIR/tools/clang-arm64" "$AOBJDIR/tools/clang++-arm64"
export CC="$AOBJDIR/tools/clang-arm64" CXX="$AOBJDIR/tools/clang++-arm64"
unset MACOSX_DEPLOYMENT_TARGET

LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B8-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B8 %s B8-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }
locked() { lock; "$@"; _rc=$?; unlock; return $_rc; }

build() {
    _rel=$1; shift
    locked bmake -C "$ROOT/$_rel" "$@"
}

echo "B8-build: libsystem_trace (os_log_send_and_compose)"
build Libraries/Libsystem/libsystem_trace -j4 all \
    || { echo "B8-build: FAIL libsystem_trace" >&2; exit 1; }

echo "B8-build: libsystem_c (_os_crash_msg)"
build Libraries/Libsystem/libsystem_c -j4 MK_PROFILE=no libsystem_c.dylib \
    || { echo "B8-build: FAIL libsystem_c" >&2; exit 1; }
# Some libsystem_c sub-makes run without the objdir in this checkout and
# leave regenerable products beside the sources; never keep them there.
( cd "$ROOT/Libraries/Libsystem/libsystem_c" && rm -rf \
    debug.linklist debug.linklist.libtool deps.c interposable.list \
    normal.linklist normal.linklist.libtool unexport.list \
    libsystem_c.a libsystem_c.dylib \
    libBase/libBase.a libFortifySource/libFortifySource.a \
    libFreeBSD/libFreeBSD.a libNetBSD/libNetBSD.a libPlatform/libPlatform.a \
    libTRE/libTRE.a libc_dyld/libc_dyld.a libc_static/libc.a \
    libc_static/libc_static.a vCancelable/libvCancelable.a \
    vDarwinExtsn/libvDarwinExtsn.a \
    vDarwinExtsnCancelable/libvDarwinExtsnCancelable.a vLegacy/libvLegacy.a )

echo "B8-build: FSEvents framework"
build Frameworks/FSEvents -j4 all \
    || { echo "B8-build: FAIL FSEvents" >&2; exit 1; }

echo "B8-build: libexpat.1.dylib"
build contrib/expat -j4 all \
    || { echo "B8-build: FAIL expat" >&2; exit 1; }
EXPAT=$AOBJDIR$ROOT/contrib/expat/libexpat.1.dylib

[ "${1:-}" = "--no-probes" ] && { echo "B8-build: PASS (no probes)"; exit 0; }

echo "B8-build: probes"
xcrun clang -O2 -o "$OUT/B8-fsevents.host" "$ROOT/tools/tests/B8-fsevents.c" \
    -framework CoreServices || { echo "B8-build: FAIL host FSEvents probe compile" >&2; exit 1; }
"$OUT/B8-fsevents.host" > "$OUT/B8-fsevents.host.txt"
if [ -f "$ROOT/tools/tests/B8-fsevents.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B8-fsevents.host.txt" "$OUT/B8-fsevents.host.txt" \
        || echo "B8-build: WARN FSEvents host reference changed" >&2
else
    cp "$OUT/B8-fsevents.host.txt" "$ROOT/tools/tests/B8-fsevents.host.txt"
fi

xcrun clang -O2 -DEDEN_NO_CORESERVICES_UMBRELLA -I"$ROOT/Frameworks/FSEvents" \
    -o "$OUT/B8-fsevents.myhost" "$ROOT/Frameworks/FSEvents/FSEvents.c" \
    "$ROOT/tools/tests/B8-fsevents.c" -framework CoreFoundation \
    || { echo "B8-build: FAIL host FSEvents self-test compile" >&2; exit 1; }
"$OUT/B8-fsevents.myhost" > "$OUT/B8-fsevents.myhost.txt" \
    || { echo "B8-build: FAIL host FSEvents self-test" >&2; cat "$OUT/B8-fsevents.myhost.txt"; exit 1; }
diff -u "$OUT/B8-fsevents.host.txt" "$OUT/B8-fsevents.myhost.txt" \
    || { echo "B8-build: FAIL FSEvents differs from Apple on host" >&2; exit 1; }

GIT=/Library/Developer/CommandLineTools/usr/libexec/git-core/git \
    sh "$ROOT/tools/tests/B7-git-probe.sh" > "$OUT/B8-git-probe.host.txt"
if [ -f "$ROOT/tools/tests/B8-git-probe.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B8-git-probe.host.txt" "$OUT/B8-git-probe.host.txt" \
        || echo "B8-build: WARN git host reference changed" >&2
else
    cp "$OUT/B8-git-probe.host.txt" "$ROOT/tools/tests/B8-git-probe.host.txt"
fi

{
    B8_HTTPS_HOST=1 sh "$ROOT/tools/tests/B8-https-probe.sh" curl
    B8_HTTPS_HOST=1 GIT=/Library/Developer/CommandLineTools/usr/bin/git \
        sh "$ROOT/tools/tests/B8-https-probe.sh" git
} > "$OUT/B8-https.host.txt"
if [ -f "$ROOT/tools/tests/B8-https.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B8-https.host.txt" "$OUT/B8-https.host.txt" \
        || { echo "B8-build: FAIL HTTPS host reference changed" >&2; exit 1; }
else
    cp "$OUT/B8-https.host.txt" "$ROOT/tools/tests/B8-https.host.txt"
fi

"$CC" --sysroot="$SDK" -arch arm64 -mmacosx-version-min="$MACOS_VERSION_MIN" -O2 \
    -DEDEN_NO_CORESERVICES_UMBRELLA \
    -I"$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Headers" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$OUT/B8-fsevents" "$ROOT/tools/tests/B8-fsevents.c" \
    -framework CoreServices \
    || { echo "B8-build: FAIL guest FSEvents probe compile" >&2; exit 1; }

"$CC" --sysroot="$SDK" -arch arm64 -mmacosx-version-min="$MACOS_VERSION_MIN" -O2 \
    -I"$ROOT/Frameworks/Security/eden" \
    -o "$OUT/B8-tlsprobe" "$ROOT/tools/tests/B8-tlsprobe.c" \
    -framework Security -framework CoreFoundation \
    || { echo "B8-build: FAIL guest TLS probe compile" >&2; exit 1; }

tar --no-fflags --no-xattrs --no-mac-metadata -cf "$OUT/B8-git-stage.tar" -C / \
    Library/Developer/CommandLineTools/usr/bin/git \
    Library/Developer/CommandLineTools/usr/libexec/git-core \
    Library/Developer/CommandLineTools/usr/share/git-core

lock
mkdir -p "$SYSROOT/usr/lib" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B8"
install -m 755 "$EXPAT" "$SYSROOT/usr/lib/libexpat.1.dylib"
mkdir -p "$SDK/usr/include"
install -m 644 "$ROOT/contrib/expat/lib/expat.h" "$SDK/usr/include/expat.h"
install -m 644 "$ROOT/contrib/expat/lib/expat_external.h" "$SDK/usr/include/expat_external.h"
install -m 755 "$ROOT/tools/tests/B8-fsevents-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 755 "$OUT/B8-fsevents" "$SYSROOT/usr/local/bin/"
install -m 755 "$OUT/B8-tlsprobe" "$SYSROOT/usr/local/bin/"
install -m 755 "$ROOT/tools/tests/B7-git-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 755 "$ROOT/tools/tests/B8-https-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 644 "$ROOT/tools/tests/B8-fsevents.host.txt" "$SYSROOT/usr/local/share/B8/"
install -m 644 "$ROOT/tools/tests/B8-git-probe.host.txt" "$SYSROOT/usr/local/share/B8/git-probe.host.txt"
install -m 644 "$ROOT/tools/tests/B8-https.host.txt" "$SYSROOT/usr/local/share/B8/https-probe.host.txt"
install -m 644 "$OUT/B8-git-stage.tar" "$SYSROOT/usr/local/share/B8/git-stage.tar"
unlock

shasum -a 256 "$SYSROOT/usr/lib/libexpat.1.dylib" \
    "$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents" \
    "$SYSROOT/usr/lib/system/libsystem_c.dylib" \
    "$SYSROOT/usr/lib/system/libsystem_trace.dylib" \
    "$SYSROOT/usr/local/bin/B8-fsevents"
echo "B8-build: PASS"
