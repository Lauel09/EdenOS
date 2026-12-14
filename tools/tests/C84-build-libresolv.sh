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
mkdir -p "$OUT" "$OBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJDIR/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJDIR/tools/clang++-arm64"
chmod +x "$OBJDIR/tools/clang-arm64" "$OBJDIR/tools/clang++-arm64"

deadline=$(( $(date +%s) + 600 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C84-build-libresolv: FAIL buildlock busy >600s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'C84 %s libresolv build\n' "$$" > "$LOCK/owner"

SRC="$ROOT/Libraries/Libsystem/libresolv"
LIBOBJ="$OBJDIR$ROOT/Libraries/Libsystem/libresolv"
mkdir -p "$LIBOBJ"
SRCS="base64.c dns.c dns_async.c dns_util.c dst_api.c dst_hmac_link.c dst_support.c ns_date.c ns_name.c ns_netint.c ns_parse.c ns_print.c ns_samedomain.c ns_sign.c ns_ttl.c ns_verify.c res_comp.c res_data.c res_debug.c res_findzonecut.c res_init.c res_mkquery.c res_mkupdate.c res_query.c res_send.c res_sendsigned.c res_update.c"
CFLAGS="--sysroot=$SDK -mmacos-version-min=10.15 -D__APPLE__ -fno-common -Wno-int-conversion -Wno-implicit-int -Wno-implicit-function-declaration -Wno-deprecated-declarations -I$SRC -I$ROOT/Libraries/Libsystem/libsystem_c/fbsdcompat -I$ROOT/Libraries/Libsystem/libsystem_info/lookup.subproj -I$ROOT/BSD/usr.sbin/mDNSResponder/mDNSShared -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$SDK/usr/include -I$SDK/usr/include/arpa -D__libresolv__ -fPIC -DPIC"
: > "$OUT/libresolv-build.log"
for f in $SRCS; do
    o="$LIBOBJ/${f%.c}.o"
    "$OBJDIR/tools/clang-arm64" $CFLAGS -c "$SRC/$f" -o "$o" >> "$OUT/libresolv-build.log" 2>&1 || {
        echo "C84-build-libresolv: FAIL compile $f"; tail -20 "$OUT/libresolv-build.log"; exit 1; }
done
rm -f "$LIBOBJ/libresolv.a"
"$TC/usr/bin/llvm-ar" rcs "$LIBOBJ/libresolv.a" "$LIBOBJ"/*.o >> "$OUT/libresolv-build.log" 2>&1 || {
    echo "C84-build-libresolv: FAIL ar"; tail -20 "$OUT/libresolv-build.log"; exit 1; }
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -fuse-ld="$TC/usr/bin/ld64" \
    -shared -dylib -o "$OUT/libresolv.9.dylib" \
    -Wl,-syslibroot,"$SDK" -Wl,-install_name,/usr/lib/libresolv.9.dylib \
    -Wl,-current_version,9.0.0 -Wl,-compatibility_version,1.0.0 \
    -Wl,-force_load,"$LIBOBJ/libresolv.a" -lSystem >> "$OUT/libresolv-build.log" 2>&1 || {
        echo "C84-build-libresolv: FAIL link"; tail -20 "$OUT/libresolv-build.log"; exit 1; }
cp -f "$OUT/libresolv.9.dylib" "$SYSROOT/usr/lib/libresolv.9.dylib"
ln -sf libresolv.9.dylib "$SYSROOT/usr/lib/libresolv.dylib"
rm -rf "$LOCK"
trap - EXIT INT TERM
echo "C84-build-libresolv: PASS"
for f in usr/lib/libresolv.9.dylib usr/lib/libresolv.dylib; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
