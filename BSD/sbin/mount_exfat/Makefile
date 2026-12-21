# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG = mount_exfat
MAN=
SRCS = mount_exfat.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra \
	-I${.CURDIR}/../../../Libraries/libfuse/include
LDFLAGS += --sysroot=${EDEN_SDKROOT} -L${SYSROOT_DIR}/usr/lib -lfuse -lpthread -lSystem

BINDIR = /sbin

.include <bsd.prog.mk>
