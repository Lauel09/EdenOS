#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B17: build mDNSResponder (mDNSPosix) and the B17 differential probe for
# arm64, stage into $SYSROOT (default <eden>/build/sysroot-B17), and produce
# the host golden tools/tests/B17-probe.host.txt.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B17}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=$ROOT/out/B17
SRC=$ROOT/BSD/usr.sbin/mDNSResponder
LOG=$OUT/build.log
CC=$TC/usr/bin/clang

mkdir -p "$OUT/obj"
[ -d "$SDK" ] || { echo "B17-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B17-build: SKIP toolchain missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "B17-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'B17 %s B17-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

MDNS_CFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -D__RAVYNOS__ -DHAVE_IPV6=1 -DMDNS_UDS_SERVERPATH=\"/var/run/mDNSResponder\" -DPID_FILE=\"/var/run/mDNSResponder.pid\" -I$SRC/mDNSCore -I$SRC/mDNSShared -I$SRC/mDNSPosix"
PROBE_CFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -I$SRC/mDNSShared"

lock_acquire
: > "$LOG"
rm -f "$OUT"/obj/*.o "$OUT/mDNSResponder" "$OUT/B17-probe" "$OUT/B17-probe-host"

for f in mDNSCore/mDNS.c mDNSCore/DNSCommon.c mDNSCore/uDNS.c \
         mDNSCore/CryptoAlg.c mDNSCore/DNSDigest.c \
         mDNSPosix/mDNSPosix.c mDNSPosix/mDNSUNP.c mDNSPosix/PosixDaemon.c \
         mDNSPosix/posix_utilities.c \
         mDNSShared/uds_daemon.c mDNSShared/dnssd_ipc.c mDNSShared/mDNSDebug.c \
         mDNSShared/ClientRequests.c \
         mDNSShared/PlatformCommon.c mDNSShared/GenLinkedList.c; do
    $CC $MDNS_CFLAGS -c -o "$OUT/obj/$(basename "$f" .c).o" "$SRC/$f" >>"$LOG" 2>&1 || {
        echo "B17-build: FAIL compile $f (log $LOG)" >&2
        exit 1
    }
done

$CC $MDNS_CFLAGS -Wl,-no_uuid -o "$OUT/mDNSResponder" "$OUT"/obj/*.o \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B17-build: FAIL mDNSResponder link (log $LOG)" >&2
    exit 1
}
file "$OUT/mDNSResponder" | grep -q arm64 || { echo "B17-build: FAIL mDNSResponder not arm64" >&2; exit 1; }

$CC $PROBE_CFLAGS -Wl,-no_uuid -o "$OUT/B17-probe" "$ROOT/tools/tests/B17-probe.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B17-build: FAIL B17-probe cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/B17-probe" | grep -q arm64 || { echo "B17-build: FAIL B17-probe not arm64" >&2; exit 1; }

clang -w -O2 -o "$OUT/B17-probe-host" "$ROOT/tools/tests/B17-probe.c" >>"$LOG" 2>&1 || {
    echo "B17-build: FAIL B17-probe host build (log $LOG)" >&2
    exit 1
}
"$OUT/B17-probe-host" hostcheck > "$ROOT/tools/tests/B17-probe.host.txt" 2>&1 || {
    echo "B17-build: FAIL host reference (see tools/tests/B17-probe.host.txt)" >&2
    exit 1
}

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share" \
    "$SYSROOT/usr/include" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OUT/mDNSResponder" "$SYSROOT/usr/sbin/mDNSResponder"
chmod 755 "$SYSROOT/usr/sbin/mDNSResponder"
cp -f "$ROOT/SysApps/mDNSResponder/com.apple.mDNSResponder.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.mDNSResponder.plist"
cp -f "$SRC/mDNSShared/dns_sd.h" "$SYSROOT/usr/include/dns_sd.h"
cp -f "$OUT/B17-probe" "$SYSROOT/usr/local/bin/B17-probe"
chmod 755 "$SYSROOT/usr/local/bin/B17-probe"
cp -f "$ROOT/tools/tests/B17-probe.host.txt" "$SYSROOT/usr/local/share/B17-probe.host.txt"

# IONetworkStack BSD-attaches en0 only when a userland client asks it to;
# ravyn-ifnamer is that client (Docs/net/B1.md), and the baseline runs none.
mkdir -p "$SYSROOT/usr/libexec"
$CC -w -O1 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK \
    -I"$ROOT/Frameworks" -o "$OUT/ravyn-ifnamer" \
    "$ROOT/Kernel/Extensions/IONetworkingFamily/ifnamer/ravyn-ifnamer.c" \
    -F"$SDK/System/Library/Frameworks" -framework IOKit -framework CoreFoundation \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B17-build: FAIL ravyn-ifnamer cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/ravyn-ifnamer" | grep -q arm64 || { echo "B17-build: FAIL ravyn-ifnamer not arm64" >&2; exit 1; }
cp -f "$OUT/ravyn-ifnamer" "$SYSROOT/usr/libexec/ravyn-ifnamer"
chmod 755 "$SYSROOT/usr/libexec/ravyn-ifnamer"
cp -f "$ROOT/Kernel/Extensions/IONetworkingFamily/ifnamer/org.ravyn.ifnamer.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.ifnamer.plist"

for _p in usr/sbin/mDNSResponder \
          System/Library/LaunchDaemons/com.apple.mDNSResponder.plist \
          usr/local/bin/B17-probe \
          usr/local/share/B17-probe.host.txt \
          usr/libexec/ravyn-ifnamer \
          System/Library/LaunchDaemons/org.ravyn.ifnamer.plist; do
    printf 'B17-build: staged %s sha=%s\n' "$_p" \
        "$(shasum -a 256 "$SYSROOT/$_p" | cut -c1-16)"
done
echo "B17-build: PASS"
