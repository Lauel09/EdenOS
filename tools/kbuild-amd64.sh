#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Builds the x86_64 kernel and installs it into ../build/sysroot-amd64.
#
# Usage: REPO=$PWD BUILD=$PWD/../build sh tools/kbuild-amd64.sh
#   EDEN_SDKROOT    SDK that gets the kernel headers (default: EdenOS-amd64.sdk)
#   SYSROOT_AMD64   system root that gets the kernel (default: ../build/sysroot-amd64)
#   JOBS            parallel jobs
set -eu
: "${REPO:?}" "${BUILD:?}"
SDK=${EDEN_SDKROOT:-${BUILD}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk}
SYSROOT=${SYSROOT_AMD64:-${BUILD}/sysroot-amd64}
OBJ=${OBJ:-${BUILD}/obj-xnu-x86_64}
export REPO BUILD SDK OBJ
[ "${1:-}" = installhdrs ] || sh "${REPO}/tools/kbuild-xnu.sh" x86_64 all
[ "${1:-}" != installhdrs ] || exec sh "${REPO}/tools/kbuild-xnu.sh" x86_64 installhdrs
sh "${REPO}/tools/xnu/install-kernel.sh" "$OBJ/RELEASE_X86_64" \
    kernel "$SYSROOT" "$SDK"
