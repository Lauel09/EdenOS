# SPDX-License-Identifier: MPL-2.0
# BSD/usr.bin/sysdiagnose/Makefile

MK_WERROR = no
PROG = sysdiagnose
SRCS = sysdiagnose.c
MAN =

CFLAGS += -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
          -I${.CURDIR}/../../../contrib/libarchive/libarchive \
          -I${EDEN_SDKROOT}/usr/include
LDFLAGS += -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -larchive -lz -lSystem

.include <bsd.prog.mk>
