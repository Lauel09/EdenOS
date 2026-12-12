#!/bin/sh
# W5: build the guest SkyLight.framework client + SkyLightServer (arm64),
# stage them into sysroot-arm64, and stage the host-built first-connection
# probe.  The probe is built once on the host against the real SkyLight and
# run unmodified in the guest; its per-check output must match the committed
# host golden.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OBJ=$ROOT/out/W5
MIN=10.15
SL_INSTALL=/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight

mkdir -p "$OBJ"
[ -d "$SDK" ] || { echo "W5-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "W5-build: SKIP toolchain clang missing" >&2; exit 2; }
CLANG="$TC/usr/bin/clang"

echo "W5-build: host probe (real SkyLight) + golden check"
clang -O0 -Wall -Wextra -o "$OBJ/W5-connect-probe" \
    "$ROOT/tools/tests/W5-connect-probe.c" \
    -F/System/Library/PrivateFrameworks -framework SkyLight \
    -framework CoreGraphics || { echo "W5-build: FAIL host probe compile" >&2; exit 1; }
"$OBJ/W5-connect-probe" > "$OBJ/W5-connect-probe.host.txt" 2>&1 || true
if ! diff -u "$ROOT/tools/tests/W5-connect-probe.host.txt" \
        "$OBJ/W5-connect-probe.host.txt"; then
    echo "W5-build: FAIL host golden differs (see $OBJ)" >&2
    exit 1
fi

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "W5-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'W5 %s build-skylight\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

echo "W5-build: compiling SkyLight.framework (arm64)"
FW=$OBJ/SkyLight.framework
rm -rf "$FW"
mkdir -p "$FW/Versions/A/Headers" "$FW/Versions/A/Resources" "$FW/Versions/A/Modules"
cp -f "$ROOT/Frameworks/SkyLight/SkyLight.h" "$FW/Versions/A/Headers/SkyLight.h"
cp -f "$ROOT/Frameworks/SkyLight/Info.plist" "$FW/Versions/A/Resources/Info.plist"
(cd "$FW" && ln -sf Versions/A/SkyLight SkyLight \
    && ln -sf Versions/A/Headers Headers \
    && ln -sf Versions/A/Resources Resources \
    && ln -sf Versions/A/Modules Modules)
(cd "$FW/Versions" && ln -sf A Current)
(echo 'framework module SkyLight {'; echo '    umbrella header "SkyLight.h"'; \
 echo '    export *'; echo '    module * { export * }'; echo '}') \
 > "$FW/Versions/A/Modules/module.modulemap"

"$CLANG" --target=aarch64-apple-darwin -c -g -D__ravynos__ -pthread \
    -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks/SkyLight" -I"$ROOT/Frameworks" \
    -I"$ROOT/CoreServices" \
    -o "$OBJ/SkyLight.o" "$ROOT/Frameworks/SkyLight/SkyLight.c" \
    || { echo "W5-build: FAIL SkyLight compile" >&2; exit 1; }
"$CLANG" --target=aarch64-apple-darwin -shared -dylib \
    -mmacos-version-min=$MIN --sysroot="$SDK" \
    -Wl,-install_name,$SL_INSTALL \
    -o "$FW/Versions/A/SkyLight" -Wl,-force_load,"$OBJ/SkyLight.o" \
    -F"$SYSROOT/System/Library/Frameworks" -framework CoreFoundation -lSystem \
    || { echo "W5-build: FAIL SkyLight link" >&2; exit 1; }

echo "W5-build: compiling SkyLightServer (arm64)"
"$CLANG" --target=aarch64-apple-darwin -Wall -Wextra -g \
    -mmacos-version-min=$MIN --sysroot="$SDK" \
    -L"$SDK/usr/lib/system" \
    -o "$OBJ/SkyLightServer" "$ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
    -lSystem -lpthread \
    || { echo "W5-build: FAIL SkyLightServer compile" >&2; exit 1; }

echo "W5-build: staging to sysroot-arm64"
rm -rf "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework"
cp -cR "$FW" "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework" \
    2>/dev/null || cp -R "$FW" "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OBJ/SkyLightServer" "$SYSROOT/usr/local/bin/SkyLightServer"
cp -f "$OBJ/W5-connect-probe" "$SYSROOT/usr/local/bin/W5-connect-probe"
rm -f "$SYSROOT/System/Library/LaunchDaemons/org.ravynos.SkyLightServer.plist"
cp -f "$ROOT/CoreServices/SkyLightServer/com.apple.WindowServer.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.WindowServer.plist"
chmod 755 "$SYSROOT/usr/local/bin/SkyLightServer" \
    "$SYSROOT/usr/local/bin/W5-connect-probe"

for p in usr/local/bin/SkyLightServer usr/local/bin/W5-connect-probe \
         System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight; do
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) printf 'W5-build: %s arm64 OK\n' "$p" ;;
        *) echo "W5-build: FAIL $p not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
echo "W5-build: PASS"
