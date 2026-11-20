#!/bin/sh
# Host unit test for the PS/2 -> evdev -> kVK_ mapping table.  Ground truth is
# the Apple SDK's HIToolbox/Events.h (kVK_* virtual keycodes).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
HDRS="$SDK/System/Library/Frameworks/Carbon.framework/Frameworks/HIToolbox.framework/Headers"
BIN=${TMPDIR:-/tmp}/w2-keymap-$$

trap 'rm -f "$BIN"' EXIT
clang -I"$HDRS" -o "$BIN" "$ROOT/tools/tests/w2-keymap.c"
OUT=$("$BIN")
echo "$OUT"
echo "$OUT" | grep -a -q '^W2KEYMAP-PASS'
echo "w2-keymap: PASS (mapping matches Apple SDK HIToolbox/Events.h)"
