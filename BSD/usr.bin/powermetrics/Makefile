# SPDX-License-Identifier: MPL-2.0
# BSD/usr.bin/powermetrics/Makefile

MK_WERROR = no
PROG = powermetrics
SRCS = powermetrics.c
MAN =

CFLAGS += -std=c11 -O2 -fblocks -Wall -Wextra -Wno-nullability-completeness \
          -I${.CURDIR}/../../../Libraries/libedentelemetry/include \
          -I${.CURDIR}/../../../PrivateFrameworks/ktrace \
          -I${EDEN_SDKROOT}/usr/include
LDFLAGS += -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
           -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -ledentelemetry -framework ktrace -lSystem

.include <bsd.prog.mk>
