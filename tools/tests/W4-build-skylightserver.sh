#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OBJ=$ROOT/out/W4
mkdir -p "$OBJ" "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
[ -d "$SDK" ] || { echo "W4-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "W4-build: SKIP toolchain clang missing" >&2; exit 2; }
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "W4-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'W4 %s build-skylightserver\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
CLANG="$TC/usr/bin/clang"
echo "W4-build: compiling SkyLightServer (arm64)"
"$CLANG" --target=aarch64-apple-darwin -Wall -Wextra -g -mmacos-version-min=10.15 --sysroot="$SDK" -L"$SDK/usr/lib/system" -o "$OBJ/SkyLightServer" "$ROOT/CoreServices/SkyLightServer/SkyLightServer.c" -lSystem -lpthread || { echo "W4-build: FAIL SkyLightServer compile" >&2; exit 1; }
echo "W4-build: compiling W4-skyprobe (arm64)"
"$CLANG" --target=aarch64-apple-darwin -Wall -Wextra -g -mmacos-version-min=10.15 --sysroot="$SDK" -L"$SDK/usr/lib/system" -o "$OBJ/W4-skyprobe" "$ROOT/tools/tests/W4-skyprobe.c" -lSystem || { echo "W4-build: FAIL W4-skyprobe compile" >&2; exit 1; }
echo "W4-build: staging to sysroot-arm64"
cp -f "$OBJ/SkyLightServer" "$SYSROOT/usr/local/bin/SkyLightServer"
cp -f "$OBJ/W4-skyprobe" "$SYSROOT/usr/local/bin/W4-skyprobe"
cp -f "$ROOT/CoreServices/SkyLightServer/org.ravynos.SkyLightServer.plist" "$SYSROOT/System/Library/LaunchDaemons/org.ravynos.SkyLightServer.plist"
chmod 755 "$SYSROOT/usr/local/bin/SkyLightServer" "$SYSROOT/usr/local/bin/W4-skyprobe"
for p in usr/local/bin/SkyLightServer usr/local/bin/W4-skyprobe; do
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) printf 'W4-build: %s arm64 OK\n' "$p" ;;
        *) echo "W4-build: FAIL $p not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
echo "W4-build: PASS"
