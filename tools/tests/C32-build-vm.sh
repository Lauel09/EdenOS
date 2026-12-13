#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=$ROOT/out/C32
mkdir -p "$OUT/host"
SDK=${C32_SDK:-$(xcrun --sdk macosx --show-sdk-path)}
xcrun clang -arch arm64 -isysroot "$SDK" -mmacosx-version-min=10.15 \
    -O1 -g -fblocks -Wall -Wno-deprecated-declarations \
    -o "$OUT/host/C32-vm" "$ROOT/tools/tests/C32-vm.m" -lobjc
"$OUT/host/C32-vm" > "$OUT/host/C32-vm.out" 2>&1 || true
grep -a '^C32-' "$OUT/host/C32-vm.out" > "$OUT/host/C32-vm.host.txt"
echo "C32-build-vm: host lines $(wc -l < "$OUT/host/C32-vm.host.txt")"
cat "$OUT/host/C32-vm.host.txt"
