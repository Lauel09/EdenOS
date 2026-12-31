# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
SUBDIR =
KEXT = IOSurfaceRoot
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.edenos.iokit.IOSurfaceRoot
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

SRCS = IOSurfaceRoot.cpp

CFLAGS = -Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-Wno-deprecated-declarations \
	-Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix \
	-I${.CURDIR} \
	-I${ROOT_SOURCE_DIR}/include \
	-I${.CURDIR:H}/EdenGPUCore \
	-I${.CURDIR}/../../../Frameworks/IOSurface \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

# The SDK's user-space mach/mach_init.h defines current_task() as a macro,
# which breaks kern/task.h's current_task() declaration when the generated
# kernel mach headers are absent (fresh objdir). Kernel code does not use the
# user-space mach_init definitions, so skip that header.
CFLAGS += -D_MACH_INIT_=1

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
