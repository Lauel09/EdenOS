# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

MK_WERROR = no
SUBDIR =
KEXT = EdenAHCIPort
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.driver.EdenAHCIPort
BUNDLE_VERSION = 1.0.0

SRCS = EdenAHCIPort.cpp EdenAHCIDisk.cpp

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-sign-conversion \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/Headers \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

# Standalone kext builds (E2-build-kext.sh) have no EXPORT_HDRS objdir: the
# generated mach headers live in the SDK Kernel.framework (searched first
# above), and kernel headers must be compiled as private (kern/task.h
# declares current_task() only in the non-private branch, which the user
# mach_init.h macro then breaks).
CFLAGS += -DMACH_KERNEL_PRIVATE=1 -DXNU_KERNEL_PRIVATE=1
CXXFLAGS += -fno-use-cxa-atexit

.if !empty(EXTRA_LDFLAGS)
LDFLAGS += ${EXTRA_LDFLAGS}
.endif

# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# CONFIG_EMBEDDED matches the embedded BCM2837 kernel (OSMetaClass.h:161): vtable padding 0.
# Prepend in-tree libkern so OSMetaClass.h comes from there, not the SDK
# Kernel.framework copy (which has no XNU_KERNEL_PRIVATE/CONFIG_EMBEDDED branch).
CFLAGS := -I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern ${CFLAGS}
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h
LDFLAGS += --target=aarch64-apple-darwin19
.else
CFLAGS += -arch x86_64 -mno-avx -mno-avx2 -mno-fma
LDFLAGS += -arch x86_64
.endif

.include <rvn.kext.mk>
