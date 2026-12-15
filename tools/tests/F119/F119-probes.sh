#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F119}
SDK=$(xcrun --show-sdk-path)
SRC=$ROOT/tools/tests/F119
OUT=$ROOT/out/F119
STAGE=${1:-}
FONTS="Inter-Regular.ttf|Inter-Bold.ttf|C059-Roman.ttf|NimbusMonoPS-Regular.ttf|Font Awesome 6 Free-Solid-900.otf|InterVariable.ttf|InterVariable-Italic.ttf"
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$SRC/golden"
rm -rf "$OUT/fonts"
mkdir -p "$OUT/fonts"

oldIFS=$IFS; IFS='|'
for f in $FONTS; do
    if [ -f "$ROOT/SystemLibrary/Fonts/TTF/$f" ]; then
        cp -f "$ROOT/SystemLibrary/Fonts/TTF/$f" "$OUT/fonts/$f"
    else
        git -C "$ROOT" show "HEAD:SystemLibrary/Fonts/TTF/$f" > "$OUT/fonts/$f"
    fi
done
IFS=$oldIFS
mv -f "$OUT/fonts/Font Awesome 6 Free-Solid-900.otf" "$OUT/fonts/FontAwesome6Free-Solid-900.otf"

clang -O1 -mmacosx-version-min=11.0 -isysroot "$SDK" -Wno-deprecated-declarations \
    -o "$OUT/host/f119-cgprobe" "$SRC/F119-cgprobe.m" \
    -framework CoreGraphics -framework CoreFoundation

"$OUT/host/f119-cgprobe" "$OUT/fonts" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/f119-cgprobe" "$OUT/fonts" > "$OUT/host/run2.txt" 2>&1
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "F119-probes: FAIL two host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f119-cgprobe.host.txt"
echo "F119-probes: host golden lines=$(wc -l < "$SRC/golden/f119-cgprobe.host.txt" | tr -d ' ')"

[ "$STAGE" = "--stage" ] || exit 0
[ -d "$SYSROOT" ] || { echo "F119-probes: FAIL missing $SYSROOT" >&2; exit 1; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F119-probes: buildlock busy" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f119/fonts"
cp "$OUT/host/f119-cgprobe" "$SYSROOT/usr/local/bin/f119-cgprobe"
cp "$SRC/golden/f119-cgprobe.host.txt" "$SYSROOT/usr/local/share/f119/f119-cgprobe.host.txt"
cp "$SRC/F119-gate.sh" "$SYSROOT/usr/local/bin/F119-gate"
chmod +x "$SYSROOT/usr/local/bin/F119-gate" "$SYSROOT/usr/local/bin/f119-cgprobe"
for f in "$OUT"/fonts/*; do cp "$f" "$SYSROOT/usr/local/share/f119/fonts/"; done
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$OUT/host/f119-cgprobe" "$SRC/golden/f119-cgprobe.host.txt"
