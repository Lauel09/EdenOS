# SPDX-License-Identifier: MPL-2.0
# EdenOS Unified CMake + Ninja + ccache Build Graph (Phase 2 Stage A).
#
# Quick start:
#   cmake --preset arm64
#   cmake --build --preset arm64 --target sysroot
#   cmake --build --preset arm64 --target boot-gate

cmake_minimum_required(VERSION 3.24)
project(EdenOS LANGUAGES C CXX OBJC OBJCXX ASM)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(EdenCommon)
include(EdenFramework)
include(EdenExternal)

# ----------------------------------------------------------------------------
# Layer 0: Build stamp + Version + Developer SDK skeleton
# ----------------------------------------------------------------------------
add_custom_target(eden-buildstamp ALL
    COMMAND sh "${CMAKE_SOURCE_DIR}/tools/build/gen-buildstamp.sh"
        --arch "${EDEN_TARGET_ARCH}"
        --out "${CMAKE_SOURCE_DIR}/include/eden/buildstamp.h"
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Stamping include/eden/buildstamp.h"
    VERBATIM
)

eden_add_bmake_stage(eden-version
    STAGE_NAME version
    OUTPUTS "${EDEN_SYSROOT}/System/Library/CoreServices/SystemVersion.plist"
)

eden_add_bmake_stage(eden-developer
    HOST_STAGE
    STAGE_NAME Developer
    TOP_SUBDIR Developer
    OUTPUTS "${EDEN_SDKROOT}/usr/include/stdlib.h"
    DEPENDS eden-version
)

# ----------------------------------------------------------------------------
# Layer 1: Kernel headers, kexts, and Apple base libraries (untouched trees)
# ----------------------------------------------------------------------------
eden_add_bmake_stage(eden-kernel
    STAGE_NAME Kernel
    TOP_SUBDIR Kernel
    OUTPUTS "${EDEN_SDKROOT}/usr/include/mach/mach.h"
    DEPENDS eden-developer
)

eden_add_bmake_stage(eden-libraries
    STAGE_NAME Libraries
    TOP_SUBDIR Libraries
    OUTPUTS
        "${EDEN_SYSROOT}/usr/lib/libSystem.B.dylib"
        "${EDEN_SYSROOT}/usr/lib/dyld"
        "${EDEN_SYSROOT}/usr/lib/libpcap.A.dylib"
    DEPENDS eden-kernel
)

eden_add_bmake_stage(eden-liblzma
    STAGE_NAME liblzma
    OUTPUTS "${EDEN_SYSROOT}/usr/lib/liblzma.5.dylib"
    DEPENDS eden-libraries
)

# ----------------------------------------------------------------------------
# Layer 2: Per-framework Ninja DAG, BSD userland, WindowServer, and probes
# ----------------------------------------------------------------------------
include(targets/40-frameworks)

eden_add_bmake_stage(eden-bsd
    STAGE_NAME BSD
    TOP_SUBDIR BSD
    OUTPUTS
        "${EDEN_SYSROOT}/sbin/launchd"
        "${EDEN_SYSROOT}/bin/sh"
    DEPENDS eden-frameworks
)

include(targets/50-userland-and-probes)
include(targets/55-harmony-shell-ui)
include(targets/56-dock)

# ----------------------------------------------------------------------------
# Layer 3: arm64 QEMU_VIRT kernel + kernelcache + unified sysroot + boot gate
# ----------------------------------------------------------------------------
set(_sysroot_deps eden-world-extras eden-harmony-theme)

if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_qemu_kernel "${EDEN_SYSROOT}/System/Library/Kernels/kernel")
    add_custom_command(
        OUTPUT "${_qemu_kernel}"
        COMMAND ${CMAKE_COMMAND} -E env
            "REPO=${CMAKE_SOURCE_DIR}"
            "BUILD=${EDEN_BUILD_DIR}"
            "JOBS=${EDEN_JOBS}"
            sh "${CMAKE_SOURCE_DIR}/tools/kbuild-arm64.sh"
        DEPENDS eden-kernel
        USES_TERMINAL
        COMMENT "[EdenOS/arm64] Building QEMU_VIRT XNU kernel"
    )
    add_custom_target(eden-kernel-qemu DEPENDS "${_qemu_kernel}")

    set(_kernelcache "${EDEN_SYSROOT}/System/Library/Kernels/kernelcache")
    add_custom_command(
        OUTPUT "${_kernelcache}"
        COMMAND sh "${CMAKE_SOURCE_DIR}/tools/tests/B1-kc.sh" "${EDEN_SYSROOT}"
        DEPENDS eden-kernel-qemu eden-kernel
        USES_TERMINAL
        COMMENT "[EdenOS/arm64] Generating coalesced kernelcache"
    )
    add_custom_target(eden-kernelcache DEPENDS "${_kernelcache}")
    list(APPEND _sysroot_deps eden-kernelcache)
elseif(EDEN_TARGET_ARCH STREQUAL "x86_64")
    set(_amd64_kernel "${EDEN_SYSROOT}/System/Library/Kernels/kernel")
    set(_amd64_system_kext_plist "${EDEN_SYSROOT}/System/Library/Extensions/System.kext/Info.plist")
    file(GLOB_RECURSE _amd64_kernel_sources CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/osfmk/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/osfmk/*.cpp"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/osfmk/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/osfmk/*.s"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/osfmk/*.defs"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/bsd/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/bsd/*.cpp"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/bsd/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/bsd/*.s"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/iokit/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/iokit/*.cpp"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/iokit/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/iokit/*.iig"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/libkern/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/libkern/*.cpp"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/libkern/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/libkern/*.s"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/pexpert/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/pexpert/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/pexpert/*.s"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/security/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/security/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/san/*.c"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/san/*.h"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/config/*"
        "${CMAKE_SOURCE_DIR}/Kernel/xnu/makedefs/*"
    )
    add_custom_command(
        OUTPUT
            "${_amd64_kernel}"
            "${_amd64_system_kext_plist}"
        COMMAND ${CMAKE_COMMAND} -E env
            "REPO=${CMAKE_SOURCE_DIR}"
            "BUILD=${EDEN_BUILD_DIR}"
            "SYSROOT_AMD64=${EDEN_SYSROOT}"
            "EDEN_SDKROOT=${EDEN_SDKROOT}"
            "JOBS=${EDEN_JOBS}"
            sh "${CMAKE_SOURCE_DIR}/tools/kbuild-amd64.sh"
        DEPENDS
            eden-kernel
            "${CMAKE_SOURCE_DIR}/tools/kbuild-amd64.sh"
            ${_amd64_kernel_sources}
        USES_TERMINAL
        COMMENT "[EdenOS/x86_64] Building amd64 XNU kernel and System.kext"
    )
    add_custom_target(eden-kernel-amd64
        DEPENDS
            "${_amd64_kernel}"
            "${_amd64_system_kext_plist}"
    )
    list(APPEND _sysroot_deps eden-kernel-amd64)
endif()

add_custom_target(sysroot ALL DEPENDS ${_sysroot_deps})

# ----------------------------------------------------------------------------
# Layer 4: Full desktop, upstream monoliths, and SwiftUI/WebKit stack
# ----------------------------------------------------------------------------
include(targets/60-desktop-stack)

if(EDEN_TARGET_ARCH STREQUAL "arm64")
    add_custom_target(boot-gate
        COMMAND sh "${CMAKE_SOURCE_DIR}/tools/tests/A64-ladder.sh"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        DEPENDS sysroot
        USES_TERMINAL
        COMMENT "[EdenOS/arm64] Running A64-ladder.sh boot gate (R1-R9)"
    )
endif()
