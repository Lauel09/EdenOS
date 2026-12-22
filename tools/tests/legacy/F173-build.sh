#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# F173-scprobe build: compile the probe on the host, refresh the committed
# host golden, and (when SYSROOT is set) stage the probe and golden into the
# sysroot for the guest test request.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F173}
OUT=${EDEN_OUT:-${TMPDIR:-/tmp}/F173}
GOLDEN=$ROOT/tools/tests/F173-scprobe.host.txt

mkdir -p "$OUT"
clang -Wno-deprecated-declarations -Wno-nonnull -mmacosx-version-min=10.15 \
	-o "$OUT/F173-scprobe" "$ROOT/tools/tests/F173-scprobe.c" \
	-framework SystemConfiguration -framework CoreFoundation
"$OUT/F173-scprobe" > "$GOLDEN"
cat "$GOLDEN"

if [ -d "$SYSROOT" ]; then
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
	cp "$OUT/F173-scprobe" "$SYSROOT/usr/local/bin/F173-scprobe"
	cp "$GOLDEN" "$SYSROOT/usr/local/share/F173-host.txt"
fi
