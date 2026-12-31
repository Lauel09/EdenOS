# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
SUBDIR =
KEXT = IOVirtIOBlock
KERNEL_PRIVATE = yes
INFO_PLIST = Info.plist
BUNDLE_IDENTIFIER = org.puredarwin.driver.IOVirtIOBlock
BUNDLE_VERSION = 1.0.0

CXXSTD = gnu++11

SRCS = IOVirtIOBlock.cpp IOVirtIOBlockDisk.cpp IOVirtIOBlockCompat.c \
	freebsd/dev/virtio/block/virtio_blk.c

CFLAGS = -DPRIVATE=1 -D__PRIVATE_SPI__ \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-Wno-deprecated-declarations -Wno-incompatible-library-redeclaration \
	-Wno-undef-prefix -Wno-shorten-64-to-32 -Wno-unused-variable \
	-Wno-unused-function -Wno-cast-qual \
	-I${.CURDIR} \
	-I${.CURDIR:H}/IOPCIFamily \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${.CURDIR:H}/IOVirtIOFamily \
	-I${.CURDIR:H}/IOVirtIOFamily/compat \
	-I${.CURDIR:H}/IOVirtIOFamily/freebsd \
	-I${.CURDIR}/freebsd \
	-I${.CURDIR}/../../xnu/iokit \
	-I${.CURDIR}/../../xnu/osfmk \
	-I${.CURDIR}/../../xnu/bsd \
	-I${.CURDIR}/../../xnu/libkern \
	-I${.CURDIR}/../../xnu \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/eden-arm64-embedded.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
