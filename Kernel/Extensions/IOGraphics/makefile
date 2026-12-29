MK_WERROR = no
SUBDIR =
KEXT = IOGOPFramebuffer
KERNEL_PRIVATE = yes
INFO_PLIST = Info-IOGOPFramebuffer.plist
BUNDLE_IDENTIFIER = com.edenos.iokit.IOGOPFramebuffer
BUNDLE_VERSION = 1.0.0
MAIN_FUNCTION = IOGraphicsFamilyModuleStart

CSTD = gnu11
CXXSTD = gnu++11

.PATH: ${.CURDIR}/IOGraphicsFamily
.PATH: ${ROOT_SOURCE_DIR}/Developer/Default.xctoolchain/lzvndecode
SRCS = IOGOPFramebuffer.cpp \
        IOGraphicsDevice.cpp \
        IOBootFramebuffer.cpp \
        IOFramebuffer.cpp \
        IOI2CInterface.cpp \
        IODisplay.cpp \
        IODisplayWrangler.cpp \
        IOBacklightDisplay.cpp \
        IOKit/graphics/tl/osmemory.cpp \
        IOFramebufferUserClient.cpp \
        IOAccelerator.cpp \
        lzvn_decode.c

SLF = /System/Library/Frameworks
CFLAGS = -DKERNEL -DPRIVATE \
        -Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-c++11-narrowing \
        -I${.CURDIR}/IOGraphicsFamily \
        -I${ROOT_SOURCE_DIR}/include \
        -I${.CURDIR}/IOGraphicsFamily/IOKit/graphics/tl \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/IOACPIFamily/include \
        -I${.CURDIR}/GTrace/Kernel -I${.CURDIR}/GMetric -I${.CURDIR} \
        -I${.CURDIR}/IONDRVSupport \
        -I${ROOT_SOURCE_DIR}/Developer/Default.xctoolchain/lzvndecode \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS
CFLAGS += -include${.CURDIR}/shims.h

#SUBDIR = IOGraphicsFamily IONDRVSupport


# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
# shims.h must come after IOInterrupts.h: it pulls IOLib.h -> IOLocks.h ->
# machine_routines.h before any source header runs.
# GRAPHICS_MODE (PE_Video.v_display) is defined only in pexpert/i386/boot.h
# (=1, boot.h:108); the arm64 boot.h has no such macro.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*shims.h}
# CONFIG_EMBEDDED + eden-arm64-embedded.h (TARGET_OS_IPHONE=1) match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-DGRAPHICS_MODE=1 \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h -include${.CURDIR}/shims.h
LDFLAGS += --target=aarch64-apple-darwin19

# 12377 kernel headers: OSMetaClassBase::_ptmf2ptf lost its arm64 PAC
# discriminator argument. XNU12377_HDRS is prepended so OSMemberFunctionCast
# binds the two-argument form the 12377 kernel exports.
.if defined(XNU12377_HDRS)
CFLAGS := -I${XNU12377_HDRS} ${CFLAGS}
.endif
.endif

.include <rvn.kext.mk>
.include <bsd.subdir.mk>
