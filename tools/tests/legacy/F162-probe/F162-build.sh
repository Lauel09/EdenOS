#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F162_OUT:-/Users/ariya/eden-os/out/F162}
SYSROOT=${SYSROOT:-/Users/ariya/eden-os/build/sysroot-F162}
SDK=$(xcrun --show-sdk-path)
STAGE=0
[ "${1:-}" = "--stage" ] && STAGE=1

REALFONTS="Inter-Regular.ttf Inter-Bold.ttf InterVariable.ttf Tahoma.ttf"

mkdir -p "$OUT/obj" "$OUT/include" "$OUT/fonts" "$OUT/fw/CoreText.framework/Versions/A"
ln -sfn "$ROOT/Frameworks/CoreText" "$OUT/include/CoreText"
ln -sfn "$ROOT/Frameworks/Onyx2D" "$OUT/include/Onyx2D"

rm -f "$OUT"/obj/*.o
for f in "$ROOT"/Frameworks/CoreText/*.m; do
    b=$(basename "$f" .m)
    clang -target arm64-apple-darwin -isysroot "$SDK" -I "$OUT/include" -I "$ROOT/Frameworks/CoreText" \
        -fobjc-runtime=macosx-10.15 -fblocks -Wno-deprecated-declarations -Wno-string-plus-int -c "$f" -o "$OUT/obj/$b.o"
done

clang -target arm64-apple-darwin -dynamiclib -mmacosx-version-min=10.15 -Wl,-not_for_dyld_shared_cache \
    -install_name /System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
    -Wl,-current_version,877.2 -Wl,-compatibility_version,1.0.0 -undefined dynamic_lookup -lobjc \
    "$OUT"/obj/*.o -o "$OUT/CoreText.raw"
python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$OUT/CoreText.raw" "$OUT/CoreText"
rm -f "$OUT/CoreText.raw"
codesign -s - -f "$OUT/CoreText"
cp "$OUT/CoreText" "$OUT/fw/CoreText.framework/Versions/A/CoreText"

clang -target arm64-apple-darwin -mmacosx-version-min=11.0 -isysroot "$SDK" \
    -Wl,-flat_namespace -undefined dynamic_lookup -fblocks \
    -framework Foundation -framework CoreText -framework CoreGraphics \
    -Wno-deprecated-declarations \
    -o "$OUT/f162-ctprobe-arm64" "$HERE/F162-ctprobe.m"
python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$OUT/f162-ctprobe-arm64" "$OUT/f162-ctprobe"
chmod +x "$OUT/f162-ctprobe"
codesign -s - -f "$OUT/f162-ctprobe"

for f in $REALFONTS; do
    if [ -f "$ROOT/SystemLibrary/Fonts/TTF/$f" ]; then
        cp -f "$ROOT/SystemLibrary/Fonts/TTF/$f" "$OUT/fonts/$f"
    elif [ -f "/System/Library/Fonts/$f" ]; then
        cp -f "/System/Library/Fonts/$f" "$OUT/fonts/$f"
    elif [ -f "/System/Library/Fonts/Supplemental/$f" ]; then
        cp -f "/System/Library/Fonts/Supplemental/$f" "$OUT/fonts/$f"
    elif [ ! -f "$OUT/fonts/$f" ]; then
        git -C "$ROOT" show "HEAD:SystemLibrary/Fonts/TTF/$f" > "$OUT/fonts/$f"
    fi
done

if [ "$STAGE" = 1 ]; then
    LOCK=/Users/ariya/eden-os/coord/buildlock
    deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "buildlock busy" >&2; exit 1; }
        sleep 5
    done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT INT TERM
    FW=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A
    mkdir -p "$FW/Headers" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f162/fonts"
    cp "$OUT/CoreText" "$FW/CoreText"
    cp "$ROOT"/Frameworks/CoreText/*.h "$FW/Headers/"
    cp "$OUT/f162-ctprobe" "$SYSROOT/usr/local/bin/f162-ctprobe"
    cp "$HERE/F162-ctprobe.host.txt" "$SYSROOT/usr/local/share/f162/F162-ctprobe.host.txt"
    cp "$HERE/F162-gate.sh" "$SYSROOT/usr/local/bin/F162-gate"
    chmod +x "$SYSROOT/usr/local/bin/F162-gate" "$SYSROOT/usr/local/bin/f162-ctprobe"
    cp "$OUT/fonts"/*.ttf "$SYSROOT/usr/local/share/f162/fonts/"
    rmdir "$LOCK"
    trap - EXIT INT TERM
fi

shasum -a 256 "$OUT/CoreText" "$OUT/f162-ctprobe"
