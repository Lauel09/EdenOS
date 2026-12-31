MK_WERROR = no
SUBDIR =
KEXT = msdosfs
KERNEL_PRIVATE = yes
INFO_PLIST = Info-msdosfs_kext.plist
BUNDLE_IDENTIFIER = com.apple.filesystems.msdosfs
BUNDLE_VERSION = 1.10.0
# The VFS kext registers "msdos" with vfs_fsadd() from msdosfs_module_start
# (msdosfs_vfsops.c:1571-1599).  Without this the generated kmod_info has
# _realmain == 0 and _start returns before calling it, so getvfsbyname("msdos")
# always fails with ENODEV.  See BSD/share/mk/rvn.kext.mk:45-49,77-85.
MAIN_FUNCTION = msdosfs_module_start
ANTIMAIN_FUNCTION = msdosfs_module_stop

.PATH: ${.CURDIR}/msdosfs.kextproj/msdosfs.kmodproj
SRCS = 	msdosfs_conv.c \
	msdosfs_denode.c \
	msdosfs_fat.c \
	msdosfs_lookup.c \
	msdosfs_vfsops.c \
	msdosfs_vnops.c

# Nothing on EdenOS can load a kext again after boot, so msdosfs must not unload
# itself after an unmount: the next mount would fail with ENODEV.
CFLAGS = -DPRIVATE -DDEBUG=0 -DKERNEL=1 \
	-DMSDOSFS_AUTO_UNLOAD=0 \
	-Wno-implicit-int-conversion -Wno-sign-conversion \
	-I${.CURDIR}/include \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/iokit \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${.CURDIR:H}/IOStorageFamily \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/i386/endian.h


# arm64 (TARGET_ARCH=arm64): see IOStorageFamily/Makefile. EXTERNAL_HEADERS
# TargetConditionals.h has no __arm64__ branch (:176); use the SDK copy.
# bsd/i386/endian.h -> bsd/arm/endian.h (in-tree source, same contract).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS := ${CFLAGS:N*EXTERNAL_HEADERS*}
CFLAGS := ${CFLAGS:N*i386/endian.h}
CFLAGS += --target=aarch64-apple-darwin19 -DARM64_BOARD_CONFIG_${MACHINE_CONFIG:UQEMU_VIRT} \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/bsd/arm/endian.h \
	-include IOKit/IOInterrupts.h
LDFLAGS += --target=aarch64-apple-darwin19
.endif

.include <rvn.kext.mk>
