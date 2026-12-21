# SPDX-License-Identifier: MPL-2.0
# BSD/usr.bin/spindump/Makefile

MK_WERROR = no
PROG = spindump
SRCS = spindump.c
MAN =

CFLAGS += -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
          -I${.CURDIR}/../../../PrivateFrameworks/CoreSymbolication \
          -I${EDEN_SDKROOT}/usr/include
LDFLAGS += -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
           -F${SYSROOT_DIR}/System/Library/Frameworks \
           -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -framework CoreSymbolication -framework CoreFoundation -lSystem

.include <bsd.prog.mk>
