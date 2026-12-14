#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F47
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=${SYSROOT:-$EDEN/build/sysroot-F47}
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f47" "$EDEN/wt/out/F47"

host_probe() {
    clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/wt/out/F47/F47-aedesc-host" "$WT/tools/tests/F47-probe/aedesc.m"
    "$EDEN/wt/out/F47/F47-aedesc-host" > "$EDEN/wt/out/F47/F47-aedesc.host.txt" 2>&1
    diff -u "$WT/tools/tests/F47-probe/aedesc.host.txt" "$EDEN/wt/out/F47/F47-aedesc.host.txt" > "$EDEN/wt/out/F47/host-aedesc-diff.txt" || {
        echo "HOST GOLDEN MISMATCH"; head -n 30 "$EDEN/wt/out/F47/host-aedesc-diff.txt"; exit 1; }
    echo "HOSTOK F47-aedesc"
}

guest_probe() {
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
        -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
        -o "$SYSROOT/usr/local/bin/F47-aedesc" "$WT/tools/tests/F47-probe/aedesc.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        2> "$EDEN/wt/out/F47/guest-aedesc.log"
    echo "GUESTOK F47-aedesc"
}

host_item() {
    clang -O1 -framework Foundation -o "$EDEN/wt/out/F47/F47-itemprovider-host" "$WT/tools/tests/F47-probe/itemprovider.m"
    "$EDEN/wt/out/F47/F47-itemprovider-host" > "$EDEN/wt/out/F47/F47-itemprovider.host.txt" 2>&1
    diff -u "$WT/tools/tests/F47-probe/itemprovider.host.txt" "$EDEN/wt/out/F47/F47-itemprovider.host.txt" > "$EDEN/wt/out/F47/host-itemprovider-diff.txt" || {
        echo "HOST GOLDEN MISMATCH F47-itemprovider"; head -n 30 "$EDEN/wt/out/F47/host-itemprovider-diff.txt"; exit 1; }
    echo "HOSTOK F47-itemprovider"
}

guest_item() {
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
        -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 \
        -o "$SYSROOT/usr/local/bin/F47-itemprovider" "$WT/tools/tests/F47-probe/itemprovider.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        2> "$EDEN/wt/out/F47/guest-itemprovider.log"
    echo "GUESTOK F47-itemprovider"
}

host_url() {
    clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/wt/out/F47/F47-urlsession-host" "$WT/tools/tests/F47-probe/urlsession.m"
    timeout 60 "$EDEN/wt/out/F47/F47-urlsession-host" > "$EDEN/wt/out/F47/F47-urlsession.host.txt" 2>&1
    diff -u "$WT/tools/tests/F47-probe/urlsession.host.txt" "$EDEN/wt/out/F47/F47-urlsession.host.txt" > "$EDEN/wt/out/F47/host-urlsession-diff.txt" || {
        echo "HOST GOLDEN MISMATCH F47-urlsession"; head -n 30 "$EDEN/wt/out/F47/host-urlsession-diff.txt"; exit 1; }
    echo "HOSTOK F47-urlsession"
}

guest_url() {
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
        -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
        -o "$SYSROOT/usr/local/bin/F47-urlsession" "$WT/tools/tests/F47-probe/urlsession.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        2> "$EDEN/wt/out/F47/guest-urlsession.log"
    echo "GUESTOK F47-urlsession"
}

host_blockrr() {
    clang -O1 -framework Foundation -o "$EDEN/wt/out/F47/F47-blockrr-host" "$WT/tools/tests/F47-probe/blockrr.m"
    "$EDEN/wt/out/F47/F47-blockrr-host" > "$EDEN/wt/out/F47/F47-blockrr.host.txt" 2>&1
    diff -u "$WT/tools/tests/F47-probe/blockrr.host.txt" "$EDEN/wt/out/F47/F47-blockrr.host.txt" > "$EDEN/wt/out/F47/host-blockrr-diff.txt" || {
        echo "HOST GOLDEN MISMATCH F47-blockrr"; head -n 30 "$EDEN/wt/out/F47/host-blockrr-diff.txt"; exit 1; }
    echo "HOSTOK F47-blockrr"
}

guest_blockrr() {
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
        -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 \
        -o "$SYSROOT/usr/local/bin/F47-blockrr" "$WT/tools/tests/F47-probe/blockrr.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        2> "$EDEN/wt/out/F47/guest-blockrr.log"
    echo "GUESTOK F47-blockrr"
}

host_probe
host_item
host_url
host_blockrr
guest_probe
guest_item
guest_url
guest_blockrr
cp "$WT/tools/tests/F47-probe/aedesc.host.txt" "$SYSROOT/usr/local/share/f47/F47-aedesc.host.txt"
cp "$WT/tools/tests/F47-probe/F47-gate.sh" "$SYSROOT/usr/local/bin/F47-gate"
cp "$WT/tools/tests/F47-probe/itemprovider.host.txt" "$SYSROOT/usr/local/share/f47/F47-itemprovider.host.txt"
cp "$WT/tools/tests/F47-probe/F47-itemprovider-gate.sh" "$SYSROOT/usr/local/bin/F47-itemprovider-gate"
cp "$WT/tools/tests/F47-probe/urlsession.host.txt" "$SYSROOT/usr/local/share/f47/F47-urlsession.host.txt"
cp "$WT/tools/tests/F47-probe/F47-urlsession-gate.sh" "$SYSROOT/usr/local/bin/F47-urlsession-gate"
cp "$WT/tools/tests/F47-probe/blockrr.host.txt" "$SYSROOT/usr/local/share/f47/F47-blockrr.host.txt"
cp "$WT/tools/tests/F47-probe/F47-blockrr-gate.sh" "$SYSROOT/usr/local/bin/F47-blockrr-gate"
chmod +x "$SYSROOT/usr/local/bin/F47-aedesc" "$SYSROOT/usr/local/bin/F47-gate" \
    "$SYSROOT/usr/local/bin/F47-itemprovider" "$SYSROOT/usr/local/bin/F47-itemprovider-gate" \
    "$SYSROOT/usr/local/bin/F47-urlsession" "$SYSROOT/usr/local/bin/F47-urlsession-gate" \
    "$SYSROOT/usr/local/bin/F47-blockrr" "$SYSROOT/usr/local/bin/F47-blockrr-gate"
