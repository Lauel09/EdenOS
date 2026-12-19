# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG = diskutil
SRCS = diskutil.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra \
	-F${EDEN_SDKROOT}/System/Library/Frameworks
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework DiskArbitration -framework CoreFoundation -framework IOKit \
	-lSystem

BINDIR = /usr/sbin

.include <bsd.prog.mk>
