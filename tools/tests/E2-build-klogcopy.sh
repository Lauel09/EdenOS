#!/bin/sh
# E2: stage the kernel-log copy job body into the guest sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=$BUILD/sysroot
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$ROOT/tools/tests/E2-klogcopy.sh" "$SYSROOT/usr/local/bin/E2-klogcopy.sh"
cp -f "$ROOT/tools/tests/E2-klogcopy.plist" "$SYSROOT/System/Library/LaunchDaemons/E2-klogcopy.plist"
chmod 755 "$SYSROOT/usr/local/bin/E2-klogcopy.sh"
echo "E2-build-klogcopy: staged log-copy job"
