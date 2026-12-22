#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F174}
OUT=${EDEN_OUT:-$MAIN/../out/F174}
mkdir -p "$OUT"
clang -fobjc-arc -fblocks -framework Foundation -framework UniformTypeIdentifiers \
	-o "$OUT/F174-uttype-probe" "$ROOT/tools/tests/F174-uttype-probe.m"
"$OUT/F174-uttype-probe" > "$OUT/host-run1.txt"
"$OUT/F174-uttype-probe" > "$OUT/host-run2.txt"
diff -u "$OUT/host-run1.txt" "$OUT/host-run2.txt"
cp "$OUT/host-run1.txt" "$ROOT/tools/tests/F174-uttype-probe.host.txt"
if [ -d "$SYSROOT" ]; then
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
	cp "$OUT/F174-uttype-probe" "$SYSROOT/usr/local/bin/F174-uttype-probe"
	cp "$OUT/host-run1.txt" "$SYSROOT/usr/local/share/F174-host.txt"
fi
