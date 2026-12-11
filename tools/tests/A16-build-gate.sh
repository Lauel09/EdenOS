#!/bin/sh
# A16: build the arm64 AppKit menu/button gate.
#
# 1. Rebuild AppKit (the changed headers/menu classes) through the A14
#    framework recipe with an empty AppKit objdir so no object compiled
#    against the old NSCell/NSMenu ABI survives.
# 2. Compile tools/tests/a16-offscreen.m against the arm64 SDK and stage it
#    as /usr/local/bin/a16-offscreen.
# 3. Stage the System colour list (menu/button catalog colours) and the
#    RavynDesktop AppKit demo app.
#
# Exit: 0 = PASS, 2 = prerequisites missing, 1 = failure.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OBJROOT="$BUILD/out/arm64-obj$ROOT"
OUT="$ROOT/out/A16"
mkdir -p "$OUT"
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A16-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A16-build: SKIP toolchain clang missing" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "A16-build: FAIL buildlock busy >900s" >&2
            exit 1
        }
        sleep 2
    done
    printf 'A16 %s %s\n' "$$" "$1" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() {
    [ "${LOCKED:-0}" = 1 ] && rm -rf "$COORD/buildlock"
    LOCKED=0
}
trap 'lock_release' EXIT INT TERM

if [ "${A16_CLEAN:-0}" = 1 ]; then
    echo "A16-build: clearing AppKit objdir (header ABI changed)"
    lock_acquire "rm AppKit objdir"
    rm -rf "$OBJROOT/Frameworks/AppKit"
    lock_release
fi

echo "A16-build: AppKit (arm64) via A14 framework recipe"
APPKIT="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
[ -f "$APPKIT" ] && cp -f "$APPKIT" "$OUT/AppKit.prev"
rm -f "$APPKIT"
A14_FWONLY=1 "$ROOT/tools/tests/A14-build-ws.sh" >"$OUT/appkit-build.log" 2>&1 || {
    [ -f "$OUT/AppKit.prev" ] && cp -f "$OUT/AppKit.prev" "$APPKIT"
    tail -30 "$OUT/appkit-build.log" >&2
    echo "A16-build: FAIL AppKit build (see $OUT/appkit-build.log)" >&2
    exit 1
}
[ -f "$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" ] || {
    echo "A16-build: FAIL AppKit not staged" >&2; exit 1; }

echo "A16-build: compiling a16-offscreen (arm64)"
CFLAGS="--target=aarch64-apple-darwin -fobjc-exceptions -fno-objc-arc -g \
-mmacos-version-min=10.15 --sysroot=$SDK -pthread \
-I$ROOT/Frameworks -I$ROOT/Frameworks/Foundation/Headers \
-Wno-deprecated-declarations -Wno-nullability-completeness"
LDFLAGS="--target=aarch64-apple-darwin --sysroot=$SDK --ld-path=$TC/usr/bin/ld64 \
-pthread -F$SYSROOT/System/Library/Frameworks \
-framework AppKit -framework Foundation -framework CoreGraphics \
-framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm"
# shellcheck disable=SC2086
"$TC/usr/bin/clang" $CFLAGS -o "$OUT/a16-offscreen" \
    "$ROOT/tools/tests/a16-offscreen.m" $LDFLAGS || {
    echo "A16-build: FAIL gate compile/link" >&2; exit 1; }

file "$OUT/a16-offscreen" | grep -q 'Mach-O 64-bit executable arm64' || {
    echo "A16-build: FAIL gate is not arm64" >&2; exit 1; }

echo "A16-build: staging gate + colour lists + fonts"
lock_acquire "stage A16"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/Colors"
cp -f "$OUT/a16-offscreen" "$SYSROOT/usr/local/bin/a16-offscreen"
chmod 755 "$SYSROOT/usr/local/bin/a16-offscreen"
cp -f SystemLibrary/Colors/*.clr "$SYSROOT/System/Library/Colors/"
CT_RES="$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/Resources"
mkdir -p "$SYSROOT/private/etc/fonts" "$SYSROOT/System/Library/Fonts" "$CT_RES/Fonts"
cp -f Frameworks/CoreText/fonts.conf.ravyn "$SYSROOT/private/etc/fonts/fonts.conf"
for f in Inter-Medium.ttf NimbusSans-Regular.ttf NimbusRoman-Regular.ttf; do
    cp -f "SystemLibrary/Fonts/TTF/$f" "$SYSROOT/System/Library/Fonts/"
    cp -f "SystemLibrary/Fonts/TTF/$f" "$CT_RES/Fonts/"
done
lock_release

lock_acquire "build RavynDesktopApp"
make -C "$ROOT/SysApps/RavynDesktop/app" install TARGET_ARCH=arm64 \
    >"$OUT/demo-build.log" 2>&1 || {
    lock_release
    tail -20 "$OUT/demo-build.log" >&2
    echo "A16-build: FAIL demo app (see $OUT/demo-build.log)" >&2
    exit 1
}
lock_release

echo "A16-build: gate sha256 $(shasum -a 256 "$OUT/a16-offscreen" | cut -d' ' -f1)"
echo "A16-build: PASS"
