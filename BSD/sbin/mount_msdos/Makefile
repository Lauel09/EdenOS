# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

SUBDIR =
MK_WERROR = no
WARNS = 0
MACOS_VERSION_MIN ?= 10.15

MSDOS_SRC = ${ROOT_SOURCE_DIR}/Kernel/Extensions/msdosfs/mount_msdos.tproj
MSDOS_KMOD = ${ROOT_SOURCE_DIR}/Kernel/Extensions/msdosfs/msdosfs.kextproj/msdosfs.kmodproj
.PATH: ${MSDOS_SRC}

PROG = mount_msdos
SRCS = mount_msdos.c
MAN = mount_msdos.8

IOKIT_STORAGE = ${ROOT_SOURCE_DIR}/Kernel/Extensions/IOStorageFamily
LIBUTIL = ${ROOT_SOURCE_DIR}/BSD/lib/libutil

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -I${MSDOS_SRC} -I${MSDOS_KMOD} -I${LIBUTIL} -I${IOKIT_STORAGE} \
        -iframework ${EDEN_SDKROOT}/System/Library/Frameworks
LDFLAGS += --sysroot=${SYSROOT_DIR} -mmacos-version-min=${MACOS_VERSION_MIN} \
        ${LD:D-fuse-ld=${LD}} \
        -F${SYSROOT_DIR}/System/Library/Frameworks \
        -L${MAKEOBJDIRPREFIX}${LIBUTIL} -L${SYSROOT_DIR}/usr/lib \
        -L${SYSROOT_DIR}/usr/lib/system \
        -lutil -framework CoreFoundation -framework IOKit

BINDIR = /sbin

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/

.include <bsd.prog.mk>
