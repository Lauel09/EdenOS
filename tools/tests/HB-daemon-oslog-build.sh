#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-daemon-oslog-build.sh: Build & promote all 8 core EdenOS system daemons
# (cfprefsd, distnoted, lsd, ReportCrash, loginwindow, pboard, hidd,
# SkyLightServer) with structured os_log instrumentation into
# ../build/sysroot-arm64 under ../coord/buildlock.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
OBJDIR="$BUILD/out/arm64-obj"
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
STAGE="$OBJDIR/hb-daemon-oslog-stage"

[ -d "$SDK" ] || { echo "HB-daemon-oslog-build: missing SDK $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "HB-daemon-oslog-build: missing sysroot $SYSROOT" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "HB-daemon-oslog-build: missing clang" >&2; exit 2; }

rm -rf "$STAGE"
mkdir -p "$STAGE" "$COORD"

CC="$TC/usr/bin/clang"
LD_FLAG="--ld-path=$TC/usr/bin/ld64"
COMMON="--target=aarch64-apple-darwin --sysroot=$SDK -mmacos-version-min=11.0 -O2"

echo "HB-daemon-oslog-build: 1/8 cfprefsd"
"$CC" $COMMON -std=c11 -Wall -Wextra -Werror -fblocks "$LD_FLAG" \
    -o "$STAGE/cfprefsd" \
    "$ROOT/CoreServices/cfprefsd/bplist.c" \
    "$ROOT/CoreServices/cfprefsd/store.c" \
    "$ROOT/CoreServices/cfprefsd/cfp_auth.c" \
    "$ROOT/CoreServices/cfprefsd/main.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 2/8 distnoted"
"$CC" $COMMON -std=c11 -Wall -Wextra -Werror -fblocks "$LD_FLAG" \
    -o "$STAGE/distnoted" \
    "$ROOT/CoreServices/distnoted/broker.c" \
    "$ROOT/CoreServices/distnoted/main.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 3/8 lsd"
"$CC" $COMMON -std=c11 -Wall -Wextra -Werror "$LD_FLAG" \
    -o "$STAGE/lsd" \
    "$ROOT/CoreServices/lsd/uti.c" \
    "$ROOT/CoreServices/lsd/lsdb.c" \
    "$ROOT/CoreServices/lsd/main.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 4/8 ReportCrash"
"$CC" $COMMON -Wall -Wextra "$LD_FLAG" \
    -o "$STAGE/ReportCrash" \
    "$ROOT/CoreServices/ReportCrash/ReportCrash.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 5/8 loginwindow"
"$CC" $COMMON -Wall -Wextra -Wno-nullability-completeness "$LD_FLAG" \
    -I"$ROOT/CoreServices/loginwindow" \
    -I"$ROOT/CoreServices/SkyLightServer" \
    -L"$SDK/usr/lib/system" \
    -o "$STAGE/loginwindow" \
    "$ROOT/CoreServices/loginwindow/loginwindow.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 6/8 pboard"
"$CC" $COMMON -std=c11 -Wall -Wextra -Werror "$LD_FLAG" \
    -o "$STAGE/pboard" \
    "$ROOT/CoreServices/pboard/uti_translate.c" \
    "$ROOT/CoreServices/pboard/store.c" \
    "$ROOT/CoreServices/pboard/main.c" -lSystem -lpthread

echo "HB-daemon-oslog-build: 7/8 hidd"
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 \
    -w -O1 "$LD_FLAG" \
    -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
    -o "$STAGE/hidd" \
    "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c" \
    -framework IOKit -framework CoreFoundation -L"$SDK/usr/lib" -lSystem -lpthread
codesign -s - --pagesize 4096 \
    --entitlements "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/hidd-Entitlements.plist" \
    --force "$STAGE/hidd"

echo "HB-daemon-oslog-build: 8/8 SkyLightServer"
"$CC" $COMMON -Wall -Wextra -Wno-nullability-completeness -Wno-unused-parameter \
    -I"$ROOT/CoreServices/SkyLightServer" \
    -I"$ROOT/Frameworks" \
    -c "$ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
    -o "$STAGE/SkyLightServer.o"
"$CC" $COMMON -Wall -Wextra -Wno-nullability-completeness -Wno-unused-parameter \
    -I"$ROOT/CoreServices/SkyLightServer" \
    -I"$ROOT/Frameworks" \
    -c "$ROOT/CoreServices/SkyLightServer/CARenderServerCore.c" \
    -o "$STAGE/CARenderServerCore.o"
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=11.0 \
    "$LD_FLAG" \
    -L"$SDK/usr/lib/system" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$STAGE/SkyLightServer" \
    "$STAGE/SkyLightServer.o" "$STAGE/CARenderServerCore.o" \
    -lSystem -lpthread -framework IOKit -framework CoreFoundation -framework IOSurface

# Acquire buildlock and promote all 8 daemons + gate script into sysroot-arm64
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-daemon-oslog %s %s\n' "$$" "$(date)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/CoreServices"
cp -f "$STAGE/cfprefsd"       "$SYSROOT/usr/libexec/cfprefsd"
cp -f "$STAGE/distnoted"      "$SYSROOT/usr/libexec/distnoted"
cp -f "$STAGE/lsd"            "$SYSROOT/usr/libexec/lsd"
cp -f "$STAGE/ReportCrash"    "$SYSROOT/System/Library/CoreServices/ReportCrash"
cp -f "$STAGE/loginwindow"    "$SYSROOT/usr/local/bin/loginwindow"
cp -f "$STAGE/pboard"         "$SYSROOT/usr/libexec/pboard"
cp -f "$STAGE/hidd"           "$SYSROOT/usr/libexec/hidd"
cp -f "$STAGE/SkyLightServer" "$SYSROOT/usr/local/bin/SkyLightServer"
cp -f "$ROOT/tools/tests/HB-daemon-oslog-gate.sh" "$SYSROOT/usr/local/bin/HB-daemon-oslog-gate.sh"

chmod 755 \
    "$SYSROOT/usr/libexec/cfprefsd" \
    "$SYSROOT/usr/libexec/distnoted" \
    "$SYSROOT/usr/libexec/lsd" \
    "$SYSROOT/System/Library/CoreServices/ReportCrash" \
    "$SYSROOT/usr/local/bin/loginwindow" \
    "$SYSROOT/usr/libexec/pboard" \
    "$SYSROOT/usr/libexec/hidd" \
    "$SYSROOT/usr/local/bin/SkyLightServer" \
    "$SYSROOT/usr/local/bin/HB-daemon-oslog-gate.sh"

echo "=== PROMOTED DAEMON SHA-256 ==="
for rel in \
    usr/libexec/cfprefsd \
    usr/libexec/distnoted \
    usr/libexec/lsd \
    System/Library/CoreServices/ReportCrash \
    usr/local/bin/loginwindow \
    usr/libexec/pboard \
    usr/libexec/hidd \
    usr/local/bin/SkyLightServer \
    usr/local/bin/HB-daemon-oslog-gate.sh; do
    shasum -a 256 "$SYSROOT/$rel"
done
echo "HB-daemon-oslog-build: PASS"
