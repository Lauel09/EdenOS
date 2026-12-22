#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F124}
SDK=$(xcrun --show-sdk-path)
SRC=$ROOT/tools/tests/F124
OUT=$ROOT/out/F124
STAGE=${1:-}
PROFDIR=/System/Library/ColorSync/Profiles
PROFILES="sRGB Profile.icc:sRGB.icc|Display P3.icc:DisplayP3.icc|Generic Gray Profile.icc:GenericGray.icc|Generic CMYK Profile.icc:GenericCMYK.icc|Generic Lab Profile.icc:GenericLab.icc|ITU-2020.icc:ITU-2020.icc"
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$SRC/golden"
rm -rf "$OUT/profiles"
mkdir -p "$OUT/profiles"

oldIFS=$IFS; IFS='|'
for pair in $PROFILES; do
    src=${pair%%:*}
    dst=${pair##*:}
    cp -f "$PROFDIR/$src" "$OUT/profiles/$dst"
done
IFS=$oldIFS

clang -O1 -mmacosx-version-min=11.0 -isysroot "$SDK" -Wno-deprecated-declarations \
    -o "$OUT/host/f124-iccprobe" "$SRC/F124-iccprobe.m" \
    -framework CoreGraphics -framework CoreFoundation

"$OUT/host/f124-iccprobe" "$OUT/profiles" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/f124-iccprobe" "$OUT/profiles" > "$OUT/host/run2.txt" 2>&1
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "F124-probes: FAIL two host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f124-iccprobe.host.txt"
echo "F124-probes: host golden lines=$(wc -l < "$SRC/golden/f124-iccprobe.host.txt" | tr -d ' ')"

[ "$STAGE" = "--stage" ] || exit 0
[ -d "$SYSROOT" ] || { echo "F124-probes: FAIL missing $SYSROOT" >&2; exit 1; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F124-probes: buildlock busy" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
rm -rf "$SYSROOT/usr/local/share/f124"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f124/profiles"
cp "$OUT/host/f124-iccprobe" "$SYSROOT/usr/local/bin/f124-iccprobe"
cp "$SRC/golden/f124-iccprobe.host.txt" "$SYSROOT/usr/local/share/f124/f124-iccprobe.host.txt"
cp "$SRC/F124-gate.sh" "$SYSROOT/usr/local/bin/F124-gate"
chmod +x "$SYSROOT/usr/local/bin/F124-gate" "$SYSROOT/usr/local/bin/f124-iccprobe"
for f in "$OUT"/profiles/*; do cp "$f" "$SYSROOT/usr/local/share/f124/profiles/"; done
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$OUT/host/f124-iccprobe" "$SRC/golden/f124-iccprobe.host.txt"
