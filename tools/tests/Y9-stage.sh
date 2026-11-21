#!/bin/sh
# Y9-stage.sh -- copy the host-built Apple-SDK binaries into the guest image
# staging area.  They are placed in the SYSROOT that tools/xnu-boot.sh reads,
# unchanged: no ravyn toolchain, no re-linking, no ravyn SDK.
#
#   y9hostc, y9hostcf, y9lua  -> <sysroot>/usr/local/bin/
#   Y9HostApp.app             -> <sysroot>/Applications/Y9HostApp.app
#
# These are build/staging outputs, never git-committed.
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT="$ROOT/../build/sysroot"
BIN="$HERE/Y9-bin"

[ -d "$SYSROOT" ] || { echo "Y9-stage: no sysroot at $SYSROOT" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin"

staged=0
# TEST-IMAGE-ONLY compatibility path.  A binary linked by Apple's SDK names
# AppKit at .../Versions/C/AppKit (that is where real macOS keeps the current
# AppKit); ravyn installs its AppKit at Versions/A.  Add the Apple-faithful
# path in the staging SYSROOT so the unmodified binary can be loaded at all.
# This is NOT a source fix: the real fix (install/symlink Versions/C) is a
# cross-lane request to the AppKit owner and is recorded in the handoff.
AKVERS="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions"
if [ -d "$AKVERS/A" ] && [ ! -e "$AKVERS/C" ]; then
    ln -s A "$AKVERS/C"
    echo "Y9-stage: test-only AppKit Versions/C -> A shim (cross-lane fix needed)"
fi

# Sprint 5 adds two more real open-source CLI tools (sqlite3 shell, jq).
# NOTE: y9hostcf is deliberately NOT staged. The unmodified straightforward
# CF/Foundation binary has 2 load-time unresolved ObjC class symbols from CF
# (see Z9-cf-serial.txt / coord/logs/Z9-CROSSLANE.txt); xnu-boot refuses any
# image containing it. Z3 must fix CF's re-exports before it can be staged.
for n in y9hostc y9hostcfr y9lua y9sqlite3 y9jq y9bc Y9HostApp; do
    if [ -f "$BIN/$n" ]; then
        cp -f "$BIN/$n" "$SYSROOT/usr/local/bin/$n"
        chmod 755 "$SYSROOT/usr/local/bin/$n"
        echo "Y9-stage: /usr/local/bin/$n <- $(file -b "$BIN/$n")"
        staged=$((staged+1))
    fi
done
for s in y9lua.script y9sqlite3.script y9jq.input y9jq.filter y9bc.script; do
    if [ -f "$BIN/$s" ]; then
        cp -f "$BIN/$s" "$SYSROOT/usr/local/bin/$s"
        echo "Y9-stage: /usr/local/bin/$s"
    fi
done

if [ -d "$BIN/Y9HostApp.app" ]; then
    mkdir -p "$SYSROOT/Applications"
    rm -rf "$SYSROOT/Applications/Y9HostApp.app"
    cp -R "$BIN/Y9HostApp.app" "$SYSROOT/Applications/Y9HostApp.app"
    echo "Y9-stage: /Applications/Y9HostApp.app"
    staged=$((staged+1))
fi

echo "Y9-stage: $staged item(s) staged into $SYSROOT"
[ "$staged" -gt 0 ] || { echo "Y9-stage: nothing staged (run Y9-build.sh first)" >&2; exit 1; }
echo "Y9-stage: PASS"
