MK_WERROR = no
SUBDIR =
KEXT = AppleFileSystemDriver
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = com.apple.driver.AppleFileSystemDriver
BUNDLE_VERSION = 1.0.0

SRCS = AppleFileSystemDriver.cpp

SLF = /System/Library/Frameworks
CFLAGS = -Wno-implicit-int-conversion -Wno-sign-conversion \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${.OBJDIR} \
	-I${EDEN_SDKROOT}${SLF}/System.framework/PrivateHeaders

all: copyheaders

copyheaders:
	mkdir -p ${.OBJDIR}/hfs
	cp -f ${.CURDIR:H}/hfs/core/hfs_format.h \
	  ${.CURDIR:H}/hfs/core/hfs_unistr.h ${.OBJDIR}/hfs/


# arm64 (TARGET_ARCH=arm64): cross-compile for aarch64 against the arm64
# SDK; board macro matches the A1 kernel config (makedefs/MakeInc.def:65).
# arm/machine_routines.h declares ml_install_interrupt_handler outside
# XNU_KERNEL_PRIVATE (unlike i386) using IOInterruptHandler from
# IOKit/IOInterrupts.h, which not every TU includes first; force it.
CFLAGS := ${CFLAGS:N*EXTERNAL_HEADERS*}
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED match the embedded BCM2837 kernel build (OSMetaClass.h:161): vtable padding 0.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-private.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
