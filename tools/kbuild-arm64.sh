#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Builds the arm64 kernel and installs it into ../build/sysroot-arm64.
#
# Usage: REPO=$PWD BUILD=$PWD/../build sh tools/kbuild-arm64.sh
#   EDEN_SDKROOT    SDK that gets the kernel headers (default: EdenOS-arm64.sdk)
#   SYSROOT_ARM64   system root that gets the kernel (default: ../build/sysroot-arm64)
#   JOBS            parallel jobs
set -eu
: "${REPO:?}" "${BUILD:?}"
SDK=${EDEN_SDKROOT:-${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk}
SYSROOT=${SYSROOT_ARM64:-${BUILD}/sysroot-arm64}
OBJ=${OBJ:-${BUILD}/obj-xnu-arm64}
export REPO BUILD SDK OBJ
[ "${1:-}" = installhdrs ] || sh "${REPO}/tools/kbuild-xnu.sh" arm64 all
[ "${1:-}" != installhdrs ] || exec sh "${REPO}/tools/kbuild-xnu.sh" arm64 installhdrs
sh "${REPO}/tools/xnu/install-kernel.sh" "$OBJ/RELEASE_ARM64_QEMU_VIRT" \
    kernel.release.qemu_virt "$SYSROOT" "$SDK"
