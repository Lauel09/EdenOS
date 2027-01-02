#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Checks the built kexts against the built kernel.
#
# Usage: [BUILD=<build folder>] [XNU_OBJDIR=<kernel objects>] [KEXT_OBJ=<kext objects>]
#        tools/xnu/kexts.sh arm64|amd64 [<System/Library/Extensions>]
#
# Compares the type layouts that the kernel and the kexts share. arm64: the
# kernelcache (tools/tests/B1-kc.sh) checks the links. amd64, where the kernel
# links the kexts at boot: every import is exported, every library dependency
# resolves by the kernel's version rules, and the kernel's own linker links them.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
BUILD=$(cd "${BUILD:-$ROOT/../build}" && pwd -P)
ARCH=${1:?usage: kexts.sh arm64|amd64 [Extensions folder]}
EXT=${2:-$BUILD/sysroot-$ARCH/System/Library/Extensions}
case "$ARCH" in
    arm64) CPU=arm64 CONFIG=RELEASE_ARM64_QEMU_VIRT ;;
    amd64) CPU=x86_64 CONFIG=RELEASE_X86_64 ;;
    *) echo "kexts.sh: unknown architecture: $ARCH" >&2; exit 2 ;;
esac
OBJ=${XNU_OBJDIR:-$BUILD/obj-xnu-$CPU}
/usr/bin/python3 -I "$ROOT/tools/xnu/check-kext-abi.py" \
    "$OBJ/$CONFIG"/kernel*.dSYM/Contents/Resources/DWARF/kernel* "${KEXT_OBJ:-$BUILD}" "$CPU"
[ "$ARCH" = amd64 ] || exit 0
sh "$ROOT/tools/tests/HB-P1-HW-6-kext-symbols-gate.sh" "$EXT" "$EXT/System.kext"
/usr/bin/python3 -I "$ROOT/tools/xnu/check-kext-deps.py" "$ROOT/Kernel/xnu" "$EXT" x86_64 "$OBJ/kernel"
/usr/bin/python3 -I "$ROOT/tools/xnu/kxld-test/run.py" "$ROOT/Kernel/xnu" "$EXT" "$OBJ/kernel"
