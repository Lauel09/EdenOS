#!/bin/sh
# Host reference for tools/tests/E9-controls.sh: the same unmodified source
# built with Apple's SDK and run on the host Mac.  E9CTL_AUTOCLICK=1 has
# AppKit perform the button click (E9-controls.m) so the host output records
# the stage order and the field value the guest must match.  No Apple bytes
# or images are committed; only this script and its .host.txt output.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/E9"
SDK=$(xcrun --show-sdk-path)
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework AppKit -framework Foundation -lobjc \
    -o "$TMP/E9/E9-controls-host" "$ROOT/tools/tests/E9-controls.m"
E9CTL_AUTOCLICK=1 E9CTL_QUICK=1 "$TMP/E9/E9-controls-host" \
    > "$ROOT/tools/tests/E9-controls.host.txt" 2>&1
grep -q '^E9CTL-EDIT=clicked$' "$ROOT/tools/tests/E9-controls.host.txt"
echo "E9-controls-host: PASS (host reference in tools/tests/E9-controls.host.txt)"
