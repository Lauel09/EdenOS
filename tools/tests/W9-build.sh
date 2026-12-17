#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${EDEN_BUILD_DIR:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-W9}
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CLANG=$TC/usr/bin/clang
ENVROOT=$(dirname "${FLEET:-$ROOT/../fleet}")
COORD=$ENVROOT/coord
OUTBASE=${EDEN_OUT:-$ROOT/out}
[ -d "$OUTBASE" ] || OUTBASE=$ENVROOT/out
OUT=$OUTBASE/W9
LOG=$OUT/build.log
MIN=10.15
SL_INSTALL=/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
mkdir -p "$OUT"
[ -x "$CLANG" ] || { echo "W9-build: SKIP no clang at $CLANG" >&2; exit 2; }
[ -d "$SDK" ] || { echo "W9-build: SKIP no SDK at $SDK" >&2; exit 2; }
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || {
        echo "W9-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 2
done
printf 'W9 %s W9-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
: > "$LOG"
export TARGET_ARCH=arm64 MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-W9}
echo "W9-build: SkyLight.framework (arm64)" | tee -a "$LOG"
FW=$OUT/SkyLight.framework
rm -rf "$FW"
mkdir -p "$FW/Versions/A/Headers" "$FW/Versions/A/Resources" "$FW/Versions/A/Modules"
cp -f "$ROOT/Frameworks/SkyLight/SkyLight.h" "$FW/Versions/A/Headers/"
cp -f "$ROOT/Frameworks/SkyLight/Info.plist" "$FW/Versions/A/Resources/"
(cd "$FW" && ln -sf Versions/A/SkyLight SkyLight && ln -sf Versions/A/Headers Headers \
    && ln -sf Versions/A/Resources Resources && ln -sf Versions/A/Modules Modules)
(cd "$FW/Versions" && ln -sf A Current)
printf 'framework module SkyLight {\n    umbrella header "SkyLight.h"\n    export *\n    module * { export * }\n}\n' \
    > "$FW/Versions/A/Modules/module.modulemap"
"$CLANG" --target=aarch64-apple-darwin -c -g -O2 -D__ravynos__ -pthread \
    -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks/SkyLight" -I"$ROOT/Frameworks" -I"$ROOT/CoreServices" \
    -o "$OUT/SkyLight.o" "$ROOT/Frameworks/SkyLight/SkyLight.c" >>"$LOG" 2>&1 || {
    echo "W9-build: FAIL SkyLight compile (log $LOG)" >&2; exit 1; }
"$CLANG" --target=aarch64-apple-darwin -shared -dylib -mmacos-version-min=$MIN \
    --sysroot="$SDK" -Wl,-install_name,$SL_INSTALL \
    -o "$FW/Versions/A/SkyLight" -Wl,-force_load,"$OUT/SkyLight.o" \
    -F"$SYSROOT/System/Library/Frameworks" -framework CoreFoundation \
    -framework IOSurface -lSystem >>"$LOG" 2>&1 || {
    echo "W9-build: FAIL SkyLight link (log $LOG)" >&2; exit 1; }
rm -rf "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework"
cp -cR "$FW" "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework" 2>/dev/null \
    || cp -R "$FW" "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework"
FWBIN=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
file "$FWBIN" | grep -q arm64 || {
    echo "W9-build: FAIL framework not arm64: $(file "$FWBIN")" >&2; exit 1; }
echo "W9-build: SkyLight.framework sha256 $(shasum -a 256 "$FWBIN" | cut -d' ' -f1)" | tee -a "$LOG"
echo "W9-build: W9-conn-probe (arm64)" | tee -a "$LOG"
mkdir -p "$SYSROOT/usr/local/bin"
"$CLANG" --target=aarch64-apple-darwin -O0 -g -Wno-deprecated-declarations \
    -mmacos-version-min=$MIN --sysroot="$SDK" \
    -F"$OUT" -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/W9-conn-probe" "$ROOT/tools/tests/W9-conn-probe.c" \
    -framework SkyLight -framework CoreGraphics -lSystem >>"$LOG" 2>&1 || {
    echo "W9-build: FAIL probe compile (log $LOG)" >&2; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/W9-conn-probe"
echo "W9-build: probe sha256 $(shasum -a 256 "$SYSROOT/usr/local/bin/W9-conn-probe" | cut -d' ' -f1)" | tee -a "$LOG"
echo "W9-build: PASS"
