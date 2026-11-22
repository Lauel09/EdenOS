#!/bin/sh
# A1: rebuild ravyn AppKit from this worktree and install the resources an
# unmodified Apple-SDK Cocoa app expects: AppKit Versions/C and the System
# color catalog.  Objdirs are keyed by the original source path, so this uses
# the per-component helpers rather than bmake world (forbidden in a worktree).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SYSROOT=$ROOT/../build/sysroot
cd "$ROOT"

echo "A1: rebuild AppKit (dragging manager + key-equivalent fix)"
sh tools/tests/w1-build-appkit.sh > /tmp/A1-appkit-build.log 2>&1 || {
    tail -40 /tmp/A1-appkit-build.log >&2; exit 1; }

echo "A1: install AppKit Versions/C -> A (Apple current-version path)"
AKVERS="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions"
[ -d "$AKVERS/A" ] || { echo "A1: no AppKit Versions/A in sysroot" >&2; exit 1; }
ln -sfn A "$AKVERS/C"

echo "A1: install System color catalog into sysroot"
mkdir -p "$SYSROOT/System/Library/Colors"
cp -f SystemLibrary/Colors/*.clr "$SYSROOT/System/Library/Colors/"
ls -1 "$SYSROOT/System/Library/Colors/"

echo "A1: build + stage the unmodified host Cocoa app"
# Only the AppKit app is needed for item 3; build it with Apple's SDK exactly
# as Y9-build.sh does, then stage it (Y9-stage.sh stages whatever is present).
APP_SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
mkdir -p tools/tests/Y9-bin/Y9HostApp.app/Contents/MacOS
clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -fobjc-arc -o tools/tests/Y9-bin/Y9HostApp tools/tests/Y9-host-appkit.m \
    -framework AppKit -framework Foundation -lobjc
cp -f tools/tests/Y9-bin/Y9HostApp \
    tools/tests/Y9-bin/Y9HostApp.app/Contents/MacOS/Y9HostApp
cp -f Applications/Y9-HostApp.app/Contents/Info.plist \
    tools/tests/Y9-bin/Y9HostApp.app/Contents/Info.plist
sh tools/tests/Y9-stage.sh

echo "A1: Cocoa prerequisites installed"
