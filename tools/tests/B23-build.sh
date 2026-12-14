#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
SYSROOT=$BUILD/sysroot-B23
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
OUT=$(CDPATH= cd -- "$ROOT/../../out" && pwd -P)/B23
SRC=$ROOT/BSD/usr.sbin/mDNSResponder
LIBDIR=$ROOT/Libraries/Libsystem/libsystem_dnssd
LOG=$OUT/build.log
CC=$TC/usr/bin/clang
SLF=/System/Library/Frameworks

mkdir -p "$OUT/obj-dnssd"
[ -d "$SDK" ] || { echo "B23-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B23-build: SKIP toolchain missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "B23-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'B23 %s B23-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

DCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK \
 -DAPPLE_OSX_mDNSResponder -D_DARWIN_C_SOURCE -D__DARWIN_NON_CANCELABLE -fno-common \
 -I$SRC/mDNSShared -I$SRC/mDNSCore -I$LIBDIR \
 -I$ROOT/Libraries/Libsystem/liblaunch \
 -F$SDK$SLF -F$SDK/System/Library/PrivateFrameworks \
 -I$SDK$SLF/System.framework/Versions/B/PrivateHeaders \
 -I$SDK$SLF/Kernel.framework/Versions/A/Headers"

lock_acquire
: > "$LOG"
rm -f "$OUT"/obj-dnssd/*.o "$OUT/libsystem_dnssd.dylib" "$OUT/B23-probe" "$OUT/B23-probe-host"

for f in mDNSShared/dnssd_ipc.c mDNSShared/dnssd_clientlib.c \
         mDNSMacOSX/DNSServiceDiscovery.c mDNSShared/dnssd_clientstub.c; do
    $CC $DCFLAGS -c -o "$OUT/obj-dnssd/$(basename "$f" .c).o" "$SRC/$f" >>"$LOG" 2>&1 || {
        echo "B23-build: FAIL compile $f (log $LOG)" >&2; exit 1; }
done
$CC $DCFLAGS -c -o "$OUT/obj-dnssd/dnssd_compat.o" "$LIBDIR/dnssd_compat.c" >>"$LOG" 2>&1 || {
    echo "B23-build: FAIL compile dnssd_compat.c (log $LOG)" >&2; exit 1; }

$CC $DCFLAGS -shared -dylib -o "$OUT/libsystem_dnssd.dylib" "$OUT"/obj-dnssd/*.o \
    -Wl,-install_name,/usr/lib/system/libsystem_dnssd.dylib \
    -Wl,-exported_symbols_list,"$LIBDIR/libsystem_dnssd.exp" \
    -Wl,-current_version,2881.0.25 -Wl,-compatibility_version,1 \
    -Wl,-syslibroot,"$SDK/usr/lib" -umbrella System \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" -lSystem -ldispatch >>"$LOG" 2>&1 || {
    echo "B23-build: FAIL dylib link (log $LOG)" >&2; exit 1; }
file "$OUT/libsystem_dnssd.dylib" | grep -q arm64 || {
    echo "B23-build: FAIL dylib not arm64" >&2; exit 1; }

$CC -w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot="$SDK" \
    -Wl,-no_uuid -I"$SRC/mDNSShared" -o "$OUT/B23-probe" "$ROOT/tools/tests/B23-probe.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B23-build: FAIL B23-probe cross build (log $LOG)" >&2; exit 1; }
file "$OUT/B23-probe" | grep -q arm64 || { echo "B23-build: FAIL B23-probe not arm64" >&2; exit 1; }

clang -w -O2 -o "$OUT/B23-probe-host" "$ROOT/tools/tests/B23-probe.c" >>"$LOG" 2>&1 || {
    echo "B23-build: FAIL B23-probe host build (log $LOG)" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/lib/system" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
cp -f "$OUT/libsystem_dnssd.dylib" "$SYSROOT/usr/lib/system/libsystem_dnssd.dylib"
cp -f "$OUT/B23-probe" "$SYSROOT/usr/local/bin/B23-probe"
chmod 755 "$SYSROOT/usr/local/bin/B23-probe"
cp -f "$ROOT/tools/tests/B23-probe.host.txt" "$SYSROOT/usr/local/share/B23-probe.host.txt"

for _p in usr/lib/system/libsystem_dnssd.dylib usr/local/bin/B23-probe \
          usr/local/share/B23-probe.host.txt; do
    printf 'B23-build: staged %s sha=%s\n' "$_p" \
        "$(shasum -a 256 "$SYSROOT/$_p" | cut -c1-16)"
done
echo "B23-build: PASS"
