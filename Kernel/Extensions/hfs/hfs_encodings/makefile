MK_WERROR = no
SUBDIR =
KEXT = hfs_encodings
KERNEL_PRIVATE = yes
INFO_PLIST = HFSEncodings-Info.plist
BUNDLE_IDENTIFIER = com.apple.filesystems.hfs.encodings.kext
BUNDLE_VERSION = 1.0.0

SRCS = hfs_encodinghint.c \
	hfs_encodings_kext.cpp\
	hfs_encodings.c

SLF = /System/Library/Frameworks
CFLAGS = -DPRIVATE=1 -DKERNEL=1 \
	-Wno-implicit-int-conversion \
	-Wno-sign-conversion \
	-I${.CURDIR}/core \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${.CURDIR:H}/IOStorageFamily \
	-I${RAVYN_SDKROOT}${SLF}/System.framework/PrivateHeaders \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk/libsa/i386/types.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/disk.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/fcntl.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/attr.h


# arm64 (TARGET_ARCH=arm64): see hfs/Makefile. libsa/arm/types.h is the
# 32-bit ARM legacy header (long dev_t) and is wrong for LP64 arm64; dev_t
# comes from sys/types.h, force-included before disk.h.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*i386/types.h}
CFLAGS := ${CFLAGS:N*disk.h}
CFLAGS := ${CFLAGS:N*fcntl.h}
CFLAGS := ${CFLAGS:N*attr.h}
# XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0. ravyn-arm64-private.h supplies C11 atomics for the private libkern/os headers (TARGET_OS_IPHONE=1 would hide this header's own declarations).
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED -DXNU_KERNEL_PRIVATE \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-private.h \
	-include sys/types.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/disk.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/fcntl.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/attr.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
