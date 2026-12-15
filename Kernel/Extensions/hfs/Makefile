MK_WERROR = no
SUBDIR =
KEXT = hfs
KERNEL_PRIVATE = yes
INFO_PLIST = core/macosx-Info.plist
BUNDLE_IDENTIFIER = com.apple.filesystems.hfs.kext
BUNDLE_VERSION = 1.7
#hfs_key_roll.c
SRCS = core/hfs_resize.c \
	core/hfs_vnops.c \
	core/hfs_btreeio.c \
	core/BTreeNodeOps.c \
	core/BTree.c \
	core/rangelist.c \
	core/hfs_journal.c \
	core/hfs_fsinfo.c \
	core/hfs_chash.c \
	core/hfs_xattr.c \
	core/FileIDsServices.c \
	core/hfs_extents.c \
	core/hfs_endian.c \
	core/hfs_cprotect.c \
	core/hfs_readwrite.c \
	core/CatalogUtilities.c \
	core/BTreeWrapper.c \
	core/hfs_catalog.c \
	core/hfs_hotfiles.c \
	core/hfs_quota.c \
	core/hfs_lookup.c \
	core/hfs_search.c \
	core/hfs_vfsops.c \
	core/BTreeAllocate.c \
	core/VolumeAllocation.c \
	core/hfs_cnode.c \
	core/BTreeTreeOps.c \
	core/BTreeMiscOps.c \
	core/FileExtentMapping.c \
	core/BTreeNodeReserve.c \
	core/hfs_vfsutils.c \
	core/hfs_attrlist.c \
	core/MacOSStubs.c \
	core/BTreeScanner.c \
	core/UnicodeWrappers.c \
	core/hfs_notification.c \
	core/hfs_link.c \
	core/hfs_iokit.cpp

SLF = /System/Library/Frameworks
# Apple's hfs.kext Xcode project (core/kext.xcconfig) sets
# GCC_PREFIX_HEADER=core/kext-config.h, which defines FIFO=1, HFS_COMPRESSION=1,
# QUOTA=1 and the other Apple build defaults.  rvn.kext.mk is a bmake port and
# does not consume GCC_PREFIX_HEADER, so without an explicit -include the whole
# kext compiles with every config macro undefined (FIFO=0), which makes mkfifo()
# return EOPNOTSUPP.  Apply the same header the Apple build uses.
# Apple: xnu-12377/hfs/core/kext.xcconfig (GCC_PREFIX_HEADER).
CFLAGS = -include${.CURDIR}/core/kext-config.h \
	-DPRIVATE=1 -DKERNEL=1 -D__APPLE_API_PRIVATE=1 \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-I${.CURDIR}/core \
	-I${ROOT_SOURCE_DIR}/Kernel \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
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
CXXFLAGS = ${CFLAGS}

SUBDIR = hfs_encodings


# arm64 (TARGET_ARCH=arm64): see IOStorageFamily/Makefile.
# libsa/arm/types.h is the 32-bit ARM legacy header (long dev_t, 32-bit
# bit64_t) and is wrong for LP64 arm64; dev_t instead comes from sys/types.h
# (__darwin_dev_t), force-included before disk.h (which needs dev_t).
# EXTERNAL_HEADERS stays (as on x86): libkern aes.h needs
# <corecrypto/ccmode.h> from there; in-tree TargetConditionals.h has the
# __arm64__ branch (A1, EXTERNAL_HEADERS/TargetConditionals.h:160).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*i386/types.h}
CFLAGS := ${CFLAGS:N*disk.h}
CFLAGS := ${CFLAGS:N*fcntl.h}
CFLAGS := ${CFLAGS:N*attr.h}
# CONFIG_EMBEDDED + ravyn-arm64-embedded.h (TARGET_OS_IPHONE=1) match the embedded BCM2837 kernel (OSMetaClass.h:161/171): vtable padding 0.
# ravyn-arm64-config.h (last -include) turns QUOTA off (the kernel has no quota option) and pre-includes hfs_encodings.h so its declarations survive TARGET_OS_IPHONE=1.
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} -DCONFIG_EMBEDDED \
	-include${ROOT_SOURCE_DIR}/Kernel/Extensions/ravyn-arm64-embedded.h \
	-include sys/types.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/disk.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/fcntl.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/sys/attr.h \
	-include IOKit/IOInterrupts.h \
	-include${.CURDIR}/core/ravyn-arm64-config.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
.include <bsd.subdir.mk>
