#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F103_OUT:-$ROOT/out/F103}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F103}
SDK=$(xcrun --show-sdk-path)
STAGE=0
[ "${1:-}" = "--stage" ] && STAGE=1

rm -rf "$OUT/obj"
mkdir -p "$OUT/obj" "$OUT/include" "$OUT/fonts"
ln -sfn "$ROOT/Frameworks/CoreText" "$OUT/include/CoreText"
ln -sfn "$ROOT/Frameworks/Onyx2D" "$OUT/include/Onyx2D"

for f in "$ROOT"/Frameworks/CoreText/*.m; do
    b=$(basename "$f" .m)
    clang -target arm64-apple-darwin -isysroot "$SDK" -I "$OUT/include" -I "$ROOT/Frameworks/CoreText" \
        -fobjc-runtime=macosx-10.15 -fblocks -Wno-deprecated-declarations -c "$f" -o "$OUT/obj/$b.o"
done

clang -target arm64-apple-darwin -dynamiclib -mmacosx-version-min=10.15 -Wl,-not_for_dyld_shared_cache -Wl,-no_uuid \
    -install_name /System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
    -Wl,-current_version,877.2 -Wl,-compatibility_version,1.0.0 -undefined dynamic_lookup -lobjc \
    "$OUT"/obj/*.o -o "$OUT/CoreText.raw"
python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$OUT/CoreText.raw" "$OUT/CoreText"
rm -f "$OUT/CoreText.raw"
codesign -s - -f "$OUT/CoreText"

clang -target arm64-apple-darwin -mmacosx-version-min=11.0 -isysroot "$SDK" \
    -Wl,-flat_namespace -undefined dynamic_lookup -fblocks \
    -framework Foundation -framework CoreText -framework CoreGraphics \
    -Wno-deprecated-declarations \
    -o "$OUT/f103-ctprobe-arm64" "$HERE/F103-ctprobe.m"
python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$OUT/f103-ctprobe-arm64" "$OUT/f103-ctprobe"
chmod +x "$OUT/f103-ctprobe"
codesign -s - -f "$OUT/f103-ctprobe"

if [ -f "$ROOT/SystemLibrary/Fonts/TTF/Inter-Medium.ttf" ]; then
    cp -f "$ROOT/SystemLibrary/Fonts/TTF/Inter-Medium.ttf" "$OUT/fonts/Inter-Medium.ttf"
else
    git -C "$ROOT" show HEAD:SystemLibrary/Fonts/TTF/Inter-Medium.ttf > "$OUT/fonts/Inter-Medium.ttf"
fi

if [ "$STAGE" = 1 ]; then
    LOCK=$ROOT/../../coord/buildlock
    deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "buildlock busy" >&2; exit 1; }
        sleep 5
    done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT INT TERM
    FW=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A
    mkdir -p "$FW/Headers" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f103"
    cp "$OUT/CoreText" "$FW/CoreText"
    cp "$ROOT"/Frameworks/CoreText/*.h "$FW/Headers/"
    cp "$OUT/f103-ctprobe" "$SYSROOT/usr/local/bin/f103-ctprobe"
    cp "$HERE/F103-ctprobe.host.txt" "$SYSROOT/usr/local/share/f103/F103-ctprobe.host.txt"
    cp "$HERE/F103-gate.sh" "$SYSROOT/usr/local/bin/F103-gate"
    chmod +x "$SYSROOT/usr/local/bin/F103-gate" "$SYSROOT/usr/local/bin/f103-ctprobe"
    cp "$OUT/fonts/Inter-Medium.ttf" "$SYSROOT/usr/local/share/f103/Inter-Medium.ttf"
    rmdir "$LOCK"
    trap - EXIT INT TERM
fi

shasum -a 256 "$OUT/CoreText" "$OUT/f103-ctprobe"
