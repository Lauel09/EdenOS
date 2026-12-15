#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
BUILD=/Users/ariya/eden-os/build
COORD=/Users/ariya/eden-os/coord
DST=$BUILD/sysroot-F114
if [ -e "$DST" ]; then echo "sysroot-F114 exists"; exit 0; fi
deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "buildlock busy"; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'F114 %s sysroot clone\n' "$$" > "$COORD/buildlock/owner"
cp -cR "$BUILD/sysroot-arm64-good" "$DST.new"
mv "$DST.new" "$DST"
echo "cloned sysroot-F114 from sysroot-arm64-good"
shasum -a 256 "$DST/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface"
