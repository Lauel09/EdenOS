# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG =	ditto
SRCS =	ditto.c
MAN =

CFLAGS += -I${SYSROOT_DIR}/usr/include -I${.CURDIR}/../../../contrib/libarchive/libarchive
LDFLAGS += -L${SYSROOT_DIR}/usr/lib -larchive

.include <bsd.prog.mk>
