#!/bin/sh
# D2: refresh the objdir's generated AppKit headers from this worktree's
# owned NSColor sources, then rebuild AppKit with C1's lane helper.
# bmake objdirs are keyed by the original source path, so the generated
# header under $OBJ/hdr would otherwise shadow our new NSColor.h/messages.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
OBJ=$ROOT/../build$SRCKEY/Frameworks/AppKit
HDR=$OBJ/hdr/AppKit

mkdir -p "$HDR"
cp -f "$ROOT/Frameworks/AppKit/NSColor.subproj/NSColor.h" "$HDR/NSColor.h"
cp -f "$ROOT/Frameworks/AppKit/NSColorSpace.h" "$HDR/NSColorSpace.h"

sh "$ROOT/tools/tests/C1-build-appkit.sh"
echo "D2: AppKit rebuilt with D2 color headers"
