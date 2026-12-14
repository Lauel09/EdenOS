#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null | xargs dirname | xargs dirname)
[ -n "$RT" ] && [ -d "$RT/coord" ] || RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
REALBASE=$RT/build
SYSROOT=${SYSROOT:-$REALBASE/sysroot-B42}
SDK=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK=$RT/coord/buildlock
OUT=$ROOT/out/B42
OBJ=$REALBASE/out/arm64-obj-B42
mkdir -p "$OUT" "$OBJ"
CC="$TC/usr/bin/clang"
CFLAGS="--target=aarch64-apple-darwin --sysroot=$SDK -O1 -g -fno-common \
  -mmacos-version-min=10.15 -Wno-nullability-completeness \
  -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$ROOT/BSD/usr.sbin/configd/nwi \
  -I$SDK/usr/include"

SRC=$ROOT/Libraries/Libsystem/libsystem_configuration
for f in configagent.c dnsinfo.c; do
    "$CC" $CFLAGS -fPIC -c "$SRC/$f" -o "$OBJ/${f%.c}-b42.o" >> "$OUT/lib-build.log" 2>&1 || {
        echo "B42-lib-build: FAIL compile $f"; tail -20 "$OUT/lib-build.log"; exit 1; }
done
"$TC/usr/bin/llvm-ar" rcs "$OBJ/libsystem_configuration-b42.a" "$OBJ/configagent-b42.o" "$OBJ/dnsinfo-b42.o" >> "$OUT/lib-build.log" 2>&1
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 \
    -fuse-ld="$TC/usr/bin/ld64" -shared -dylib \
    -o "$OUT/libsystem_configuration.dylib" \
    -Wl,-syslibroot,"$SDK/usr/lib" -Wl,-install_name,/usr/lib/system/libsystem_configuration.dylib \
    -Wl,-current_version,1385.60.3 -Wl,-compatibility_version,1.0.0 \
    -umbrella System -Wl,-force_load,"$OBJ/libsystem_configuration-b42.a" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lxpc -ldispatch -lSystem >> "$OUT/lib-build.log" 2>&1 || {
        echo "B42-lib-build: FAIL link"; tail -20 "$OUT/lib-build.log"; exit 1; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B42-lib-build: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'B42 %s libsystem_configuration build\n' "$$" > "$LOCK/owner"
mkdir -p "$SYSROOT/usr/lib/system"
cp -f "$OUT/libsystem_configuration.dylib" "$SYSROOT/usr/lib/system/libsystem_configuration.dylib"
rm -rf "$LOCK"
trap - EXIT INT TERM
echo "B42-lib-build: PASS"
echo "  usr/lib/system/libsystem_configuration.dylib $(shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_configuration.dylib" | cut -d' ' -f1)"
