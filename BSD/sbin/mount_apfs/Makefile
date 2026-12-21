# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG = mount_apfs
MAN=
SRCS = mount_apfs.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra -Wno-sign-compare \
	-I${.CURDIR}/../../../Libraries/libfuse/include \
	-I${.CURDIR}/../../../Libraries/zlib \
	-I${.CURDIR}/../../../contrib/lzfse/src
LDFLAGS += --sysroot=${EDEN_SDKROOT} -L${SYSROOT_DIR}/usr/lib \
	-lfuse -llzfse -lz.1 -lpthread -lSystem

BINDIR = /sbin

.include <bsd.prog.mk>
