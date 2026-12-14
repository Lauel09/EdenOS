#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
REALBASE=$RT/build
SYSROOT=${SYSROOT:-$REALBASE/sysroot-C84}
OBJDIR=$REALBASE/out/arm64-obj-C84
SDK=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK=$RT/coord/buildlock
OUT=$ROOT/out/C84
SRC=$ROOT/Libraries/Libsystem/libsystem_info
LIBOBJ=$OBJDIR$SRC
mkdir -p "$OUT" "$OBJDIR/tools" "$LIBOBJ" "$SYSROOT/usr/lib/system"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJDIR/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJDIR/tools/clang++-arm64"
chmod +x "$OBJDIR/tools/clang-arm64" "$OBJDIR/tools/clang++-arm64"

deadline=$(( $(date +%s) + 1800 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C84-build-libsystem-info: FAIL buildlock busy >1800s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'C84 %s libsystem_info build\n' "$$" > "$LOCK/owner"

HDRS="-I$SRC -I$SRC/Libinfo -I$SRC/gen.subproj -I$SRC/nis.subproj -I$SRC/lookup.subproj -I$SRC/membership.subproj -I$ROOT/Libraries/Libsystem/liblaunch -I$ROOT/Libraries/Libsystem/libsystem_notify -I$ROOT/Libraries/Libsystem/libdispatch/private -I$ROOT/Libraries/Libsystem/libresolv -I$ROOT/Libraries/openbsm -I$ROOT/Libraries/Libsystem/libsystem_c/locale -I$ROOT/Libraries/Libsystem/libsystem_trace -I$ROOT/BSD/usr.sbin/mDNSResponder/mDNSShared -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$ROOT/BSD/sbin/launchd -I$SDK/usr/include/arpa -I$SDK/usr/local/include/kernel -I$ROOT/Kernel/xnu/libkern -I$SDK/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders"
CFLAGS="--sysroot=$SDK -mmacos-version-min=10.15 -DPRIVATE -D__APPLE__ -fblocks -fno-common -DDISPATCH_USE_DTRACE=0 -DINET6 -D__DARWIN_NON_CANCELABLE -DCONFIG_MAC -DSYNTH_ROOTFS -DTARGET_OS_BRIDGE=0 -Wno-int-conversion -Wno-implicit-int $HDRS -include$ROOT/Libraries/Libsystem/libsystem_trace/log.h"
: > "$OUT/libsystem-info-build.log"
( cd "$LIBOBJ" && "$TC/usr/bin/mig" -mmacos-version-min=10.15 $HDRS -D__MigTypeCheck -novouchers -header notify_ipc.h "$ROOT/Libraries/Libsystem/libsystem_notify/notify_ipc.defs" ) >> "$OUT/libsystem-info-build.log" 2>&1 || {
    echo "C84-build-libsystem-info: FAIL mig"; tail -20 "$OUT/libsystem-info-build.log"; exit 1; }
SRCS=$(awk '/^SRCS =/{f=1} /^\.PATH/{exit} f{print}' "$SRC/makefile" | tr '\n\\' ' ' | sed 's/^SRCS =//; s/[[:space:]][[:space:]]*/ /g')
OBJS=""
for f in $SRCS notify_ipcUser.c; do
    case "$f" in
        ./*) src="$SRC/${f#./}" ;;
        *) src="$f" ;;
    esac
    case "$f" in
        ./*) o="$LIBOBJ/$(basename "${f#./}" .c).o" ;;
        notify_ipcUser.c) src="$LIBOBJ/notify_ipcUser.c"; o="$LIBOBJ/notify_ipcUser.o" ;;
        *) src="$SRC/$f"; o="$LIBOBJ/$(basename "$f" .c).o" ;;
    esac
    if [ ! -f "$src" ]; then echo "C84-build-libsystem-info: FAIL missing src $src"; exit 1; fi
    "$OBJDIR/tools/clang-arm64" $CFLAGS -I"$LIBOBJ" -c "$src" -o "$o" >> "$OUT/libsystem-info-build.log" 2>&1 || {
        echo "C84-build-libsystem-info: FAIL compile $f"; tail -30 "$OUT/libsystem-info-build.log"; exit 1; }
    OBJS="$OBJS $o"
done
rm -f "$LIBOBJ/libsystem_info.a"
"$TC/usr/bin/llvm-ar" rcs "$LIBOBJ/libsystem_info.a" $OBJS >> "$OUT/libsystem-info-build.log" 2>&1 || {
    echo "C84-build-libsystem-info: FAIL ar"; tail -20 "$OUT/libsystem-info-build.log"; exit 1; }
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -fuse-ld="$TC/usr/bin/ld64" \
    -shared -dylib -o "$OUT/libsystem_info.dylib" \
    -Wl,-force_load,"$LIBOBJ/libsystem_info.a" \
    -Wl,-syslibroot,"$SDK/usr/lib" -umbrella System \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" \
    -Wl,-current_version,0.7.1 -Wl,-compatibility_version,1 \
    -Wl,-install_name,/usr/lib/system/libsystem_info.dylib \
    -lsystem_c -lxpc -lsystem_blocks -lsystem_malloc -lsystem_platform \
    -lsystem_kernel -lsystem_trace -lsystem_dnssd -lsystem_notify \
    -ldispatch -ldyld -lsystem_pthread >> "$OUT/libsystem-info-build.log" 2>&1 || {
        echo "C84-build-libsystem-info: FAIL link"; tail -30 "$OUT/libsystem-info-build.log"; exit 1; }
cp -f "$OUT/libsystem_info.dylib" "$SYSROOT/usr/lib/system/libsystem_info.dylib"
rm -rf "$LOCK"
trap - EXIT INT TERM
echo "C84-build-libsystem-info: PASS"
echo "  usr/lib/system/libsystem_info.dylib $(shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_info.dylib" | cut -d' ' -f1)"
