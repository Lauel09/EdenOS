#!/bin/sh
# D2: host ground truth for app-icon pixel parity.  Uses Apple's public
# NSImage API on an unmodified host .icns file; no Apple bytes are committed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-$ROOT/tools/tests/D2-icns.host.txt}
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
mkdir -p "$TMP/D2"
clang -w -mmacos-version-min=10.15 -isysroot "$SDK" -framework Cocoa \
    -o "$TMP/D2/D2-icnsprobe-host" "$ROOT/tools/tests/D2-icnsprobe.m"
"$TMP/D2/D2-icnsprobe-host" \
    "/System/Applications/Calculator.app/Contents/Resources/AppIcon.icns" > "$OUT" 2>&1
grep -q 'D2ICNS-DONE-' "$OUT"
echo "D2-icns-host: $(grep -c '^D2I REP' "$OUT") representations -> $OUT"
