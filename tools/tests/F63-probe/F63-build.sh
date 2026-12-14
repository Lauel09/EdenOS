#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=${EDEN:-/Users/ariya/eden-os}
WT=$EDEN/wt/F63
SYSROOT=${SYSROOT:-$EDEN/build/sysroot-F63}
OBJ=${OBJ:-$EDEN/build/out/arm64-obj-F63}
OUT=${OUT:-$EDEN/out/F63}
LOCK=$EDEN/coord/buildlock
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
WRAP=$OBJ/tools
PROBES=$WT/tools/tests/F63-probe
mkdir -p "$OUT"

host_check() {
    name=$1; src=$2; arc=$3
    clang -O1 $arc -framework Foundation -o "$OUT/$name-host" "$PROBES/$src"
    "$OUT/$name-host" > "$OUT/$name.host.txt" 2>&1
    diff -u "$PROBES/$name.host.txt" "$OUT/$name.host.txt" > "$OUT/$name.host.diff" || {
        echo "HOST GOLDEN MISMATCH $name"; head -n 30 "$OUT/$name.host.diff"; exit 1; }
    echo "HOSTOK $name"
}

guest_build() {
    name=$1; src=$2; arc=$3
    "$WRAP/clang-arm64" -O1 $arc -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        --sysroot="$SDK" -o "$OUT/$name" "$PROBES/$src" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        2> "$OUT/$name.compile.log"
    echo "GUESTOK $name"
}

local_check() {
    name=$1
    timeout 60 env DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/$name" > "$OUT/$name.local.txt" 2>&1 || true
    if diff -u "$PROBES/$name.host.txt" "$OUT/$name.local.txt" > "$OUT/$name.local.diff"; then
        echo "LOCALOK $name"
    else
        echo "LOCAL DIFF $name"; head -n 40 "$OUT/$name.local.diff"
    fi
}

host_check F63-predicate2 predicate2.m -fobjc-arc
host_check F63-filecoord filecoord.m ""
host_check F63-urlsession urlsession.m ""
host_check F63-stream stream.m ""
host_check F63-websocket websocket.m ""
guest_build F63-predicate2 predicate2.m -fobjc-arc
guest_build F63-filecoord filecoord.m ""
guest_build F63-urlsession urlsession.m ""
guest_build F63-stream stream.m ""
guest_build F63-websocket websocket.m ""
local_check F63-predicate2
local_check F63-filecoord
local_check F63-urlsession
local_check F63-stream
local_check F63-websocket

if [ "${STAGE:-yes}" = yes ]; then
    deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "LOCK TIMEOUT"; exit 1; }
        sleep 5
    done
    trap 'rm -rf "$LOCK" 2>/dev/null || true' EXIT
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f63"
    cp "$OUT/F63-predicate2" "$OUT/F63-filecoord" "$OUT/F63-urlsession" "$OUT/F63-stream" "$OUT/F63-websocket" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F63-gate.sh" "$SYSROOT/usr/local/bin/F63-gate"
    chmod +x "$SYSROOT/usr/local/bin/F63-predicate2" "$SYSROOT/usr/local/bin/F63-filecoord" "$SYSROOT/usr/local/bin/F63-urlsession" "$SYSROOT/usr/local/bin/F63-stream" "$SYSROOT/usr/local/bin/F63-websocket" "$SYSROOT/usr/local/bin/F63-gate"
    cp "$PROBES/F63-predicate2.host.txt" "$PROBES/F63-filecoord.host.txt" "$PROBES/F63-urlsession.host.txt" "$PROBES/F63-stream.host.txt" "$PROBES/F63-websocket.host.txt" "$SYSROOT/usr/local/share/f63/"
    shasum -a 256 "$SYSROOT/usr/local/bin/F63-predicate2" "$SYSROOT/usr/local/bin/F63-filecoord" "$SYSROOT/usr/local/bin/F63-urlsession" "$SYSROOT/usr/local/bin/F63-stream" "$SYSROOT/usr/local/bin/F63-gate" "$SYSROOT/usr/local/share/f63/F63-predicate2.host.txt" "$SYSROOT/usr/local/share/f63/F63-filecoord.host.txt" "$SYSROOT/usr/local/share/f63/F63-urlsession.host.txt" "$SYSROOT/usr/local/share/f63/F63-stream.host.txt" "$SYSROOT/usr/local/bin/F63-websocket" "$SYSROOT/usr/local/share/f63/F63-websocket.host.txt"
    echo STAGED
fi
echo F63-BUILD-DONE
