# SPDX-License-Identifier: MPL-2.0
# BSD/usr.bin/latency/Makefile

MK_WERROR = no
PROG = latency
SRCS = latency.c
MAN =

CFLAGS += -std=c11 -O2 -fblocks -Wall -Wextra -Wno-nullability-completeness \
          -I${.CURDIR}/../../../PrivateFrameworks/ktrace \
          -I${EDEN_SDKROOT}/usr/include
LDFLAGS += -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
           -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -framework ktrace -lSystem

.include <bsd.prog.mk>
