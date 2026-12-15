#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F99_OUT:-$ROOT/out/F99}
SYSROOT=${SYSROOT:-$ROOT/../../build/sysroot-F99}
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
    -Wl,-flat_namespace -undefined dynamic_lookup \
    -framework Foundation -framework CoreText -framework CoreGraphics \
    -o "$OUT/f99-ctprobe-arm64" "$HERE/F99-ctprobe.m"
python3 "$ROOT/tools/tests/F52-probe/F52-lower-dylib-versions.py" "$OUT/f99-ctprobe-arm64" "$OUT/f99-ctprobe"
chmod +x "$OUT/f99-ctprobe"
codesign -s - -f "$OUT/f99-ctprobe"

for pair in "SystemLibrary/Fonts/TTF/Inter-Medium.ttf Inter-Medium.ttf" \
            "SystemLibrary/Fonts/TTF/C059-Roman.ttf C059-Roman.ttf" \
            "SystemLibrary/Fonts/TTF/NimbusMonoPS-Regular.ttf NimbusMonoPS-Regular.ttf" \
            "SystemLibrary/Fonts/Inter.ttc Inter.ttc"; do
    src=${pair% *}; dst=${pair#* }
    if [ -f "$ROOT/$src" ]; then cp -f "$ROOT/$src" "$OUT/fonts/$dst"
    else git -C "$ROOT" show "HEAD:$src" > "$OUT/fonts/$dst"; fi
done

cp -f /System/Library/Fonts/SFHebrew.ttf "$OUT/fonts/SFHebrew.ttf"
cp -f /System/Library/Fonts/Supplemental/NotoSansAvestan-Regular.ttf "$OUT/fonts/NotoSansAvestan-Regular.ttf"
if [ "$STAGE" = 1 ]; then
    LOCK=$ROOT/../../coord/buildlock
    deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "buildlock busy" >&2; exit 1; }
        sleep 5
    done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT INT TERM
    FW=$SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A
    mkdir -p "$FW/Headers" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f99"
    cp "$OUT/CoreText" "$FW/CoreText"
    cp "$ROOT"/Frameworks/CoreText/*.h "$FW/Headers/"
    cp "$OUT/f99-ctprobe" "$SYSROOT/usr/local/bin/f99-ctprobe"
    cp "$HERE/F99-ctprobe.host.txt" "$SYSROOT/usr/local/share/f99/F99-ctprobe.host.txt"
    cp "$HERE/F99-gate.sh" "$SYSROOT/usr/local/bin/F99-gate"
    chmod +x "$SYSROOT/usr/local/bin/F99-gate" "$SYSROOT/usr/local/bin/f99-ctprobe"
    cp "$OUT"/fonts/* "$SYSROOT/usr/local/share/f99/"
    mkdir -p "$SYSROOT/System/Library/Fonts"
    cp "$OUT/fonts/SFHebrew.ttf" "$SYSROOT/System/Library/Fonts/SFHebrew.ttf"
    rmdir "$LOCK"
    trap - EXIT INT TERM
fi

shasum -a 256 "$OUT/CoreText" "$OUT/f99-ctprobe"
