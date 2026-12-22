#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=/Users/ariya/Documents/eden-os/build
SYSROOT="${SYSROOT_DIR:-$BUILD/sysroot-F19}"
APP_SDK=${F19_APP_SDK:-$(xcrun --show-sdk-path)}
OUT="$ROOT/out/F19"
BIN="$OUT/bin"
SRC="$ROOT/tools/tests/f19-cf"
mkdir -p "$BIN" "$SYSROOT/usr/local/bin"

xcrun --sdk macosx clang -arch arm64 -isysroot "$APP_SDK" -mmacosx-version-min=11.0 -O1 -w \
    -framework Foundation -o "$BIN/f19-cf-classes" "$SRC/classes.m"
xcrun --sdk macosx clang -arch arm64 -isysroot "$APP_SDK" -mmacosx-version-min=11.0 -O1 -w \
    -o "$BIN/f19-xpc-ownership" "$SRC/xpcdata.m"

for sym in _OBJC_CLASS_\$_NSDictionary _OBJC_CLASS_\$_NSArray \
           _OBJC_CLASS_\$_NSDate _OBJC_CLASS_\$_NSURL _OBJC_CLASS_\$_NSUserDefaults \
           _OBJC_CLASS_\$_NSRunLoop _OBJC_CLASS_\$_NSTimer _OBJC_CLASS_\$_NSSet \
           _OBJC_EHTYPE_\$_NSException ___NSArray0__struct; do
    xcrun nm -m "$BIN/f19-cf-classes" | grep -F "$sym (from CoreFoundation)" >/dev/null || {
        echo "F19: FAIL $sym is not bound to CoreFoundation"; exit 1; }
done
echo "F19: class binds to CoreFoundation OK"

"$BIN/f19-cf-classes" > "$SRC/classes.host.txt"
"$BIN/f19-xpc-ownership" > "$SRC/xpcdata.host.txt"

LOCK=/Users/ariya/Documents/eden-os/coord/buildlock
deadline=$((SECONDS + 600))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$SECONDS" -ge "$deadline" ] && { echo "F19: FAIL buildlock busy"; exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT
printf 'F19 %s probes\n' "$$" > "$LOCK/owner"
cp -f "$BIN/f19-cf-classes" "$SYSROOT/usr/local/bin/f19-cf-classes"
cp -f "$BIN/f19-xpc-ownership" "$SYSROOT/usr/local/bin/f19-xpc-ownership"
rm -rf "$LOCK"
trap - EXIT
echo "F19: installed probes; host goldens written"
