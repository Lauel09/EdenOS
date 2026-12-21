# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG =	productbuild
SRCS =	productbuild.c
MAN =

CFLAGS += -I${SYSROOT_DIR}/usr/include
LDFLAGS += -L${SYSROOT_DIR}/usr/lib -lxar -lcrypto

.include <bsd.prog.mk>
