# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

SUBDIR =
MK_WERROR = no
WARNS = 0
MACOS_VERSION_MIN ?= 10.15

MSDOS_SRC = ${ROOT_SOURCE_DIR}/Kernel/Extensions/msdosfs/fsck_msdos.tproj
.PATH: ${MSDOS_SRC}

PROG = fsck_msdos
SRCS = boot.c check.c dir.c fat.c fsutil.c main.c
MAN = fsck_msdos.8

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -I${MSDOS_SRC}
LDFLAGS += --sysroot=${SYSROOT_DIR} -mmacos-version-min=${MACOS_VERSION_MIN} \
        ${LD:D-fuse-ld=${LD}} \
        -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system

BINDIR = /sbin

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/

.include <bsd.prog.mk>
