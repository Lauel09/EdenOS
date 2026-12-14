#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
SYSROOT=${1:-$ROOT/../../build/sysroot-PD2}
MAN=$SYSROOT/System/Library/Kernels/kernelcache.manifest.json
fail=0
check() {
    if [ "$2" = 1 ]; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi
}
[ -f "$MAN" ] || { echo "FAIL manifest missing: $MAN"; exit 1; }
for id in com.apple.iokit.IONVMEFamily org.puredarwin.iokit.IOVirtIOFamily org.puredarwin.driver.IOVirtIOBlock; do
    grep -q "\"$id\"" "$MAN" && check "kernelcache contains $id" 1 || check "kernelcache contains $id" 0
done
for k in IONVMEFamily IOVirtIOFamily IOVirtIOBlock; do
    b=$SYSROOT/System/Library/Extensions/$k.kext/Contents/MacOS/$k
    if [ -f "$b" ] && file "$b" | grep -q arm64; then
        check "$k is an arm64 Mach-O" 1
    else
        check "$k is an arm64 Mach-O" 0
    fi
done
[ "$fail" = 0 ] && echo "PD2-KC PASS" || echo "PD2-KC FAIL"
exit "$fail"
