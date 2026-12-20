# SPDX-License-Identifier: MPL-2.0
.include <src.opts.mk>

SUBDIR =
PROG =	edenslotctl
SRCS =	edenslotctl.c edenboot_common.c
.PATH:	${.CURDIR}/../../../tools/bootloader

MK_WERROR = no
MAN =

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -DEDENBOOT_HOST_TEST -I${.CURDIR}/../../../tools/bootloader \
          -Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
           -fuse-ld=${LD}

HAS_TESTS =

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/

.include <bsd.prog.mk>
