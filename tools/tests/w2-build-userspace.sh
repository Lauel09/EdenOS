#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/W2
LOG=$OUT/userspace-build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "w2-build-userspace: SKIP no arm64 SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "w2-build-userspace: SKIP toolchain" >&2; exit 2; }

deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "w2-build-userspace: FAIL lock busy" >&2; exit 1; }
    sleep 2
done
printf 'W2 %s w2-build-userspace\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

echo "w2-build-userspace: clang hidd + probe (arm64)" | tee "$LOG"
"$TC/usr/bin/clang" -w -O1 --target=aarch64-apple-darwin -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
    -o "$OUT/hidd" "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/ravyn-hidd.c" \
    -framework IOKit -framework CoreFoundation -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 ||
  { echo "w2-build-userspace: FAIL hidd build (log $LOG)" >&2; exit 1; }

cp -f "$OUT/hidd" "$OUT/hidd.signed"
codesign -s - --pagesize 4096 --entitlements "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/hidd-Entitlements.plist" \
    --force "$OUT/hidd.signed" >>"$LOG" 2>&1 ||
  { echo "w2-build-userspace: FAIL hidd codesign (log $LOG)" >&2; exit 1; }

"$TC/usr/bin/clang" -w -O1 --target=aarch64-apple-darwin -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
    -F"$SDK/System/Library/Frameworks" -framework IOKit -framework CoreFoundation \
    -o "$OUT/w2-iohidprobe" "$ROOT/tools/tests/w2-iohidprobe.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 ||
  { echo "w2-build-userspace: FAIL probe build (log $LOG)" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OUT/hidd.signed" "$SYSROOT/usr/libexec/hidd"
chmod 755 "$SYSROOT/usr/libexec/hidd"
cp -f "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/com.apple.hidd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.hidd.plist"
cp -f "$OUT/w2-iohidprobe" "$SYSROOT/usr/local/bin/w2-iohidprobe"
chmod 755 "$SYSROOT/usr/local/bin/w2-iohidprobe"
echo "w2-build-userspace: staged hidd $(file -b "$SYSROOT/usr/libexec/hidd")" | tee -a "$LOG"
echo "w2-build-userspace: staged probe $(file -b "$SYSROOT/usr/local/bin/w2-iohidprobe")" | tee -a "$LOG"
echo "w2-build-userspace: PASS"
