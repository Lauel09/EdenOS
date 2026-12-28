# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG = diskarbitrationd
SRCS = main.c da_auth.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra \
	-I${.CURDIR} \
	-I${.CURDIR}/../../Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework DiskArbitration -framework CoreFoundation -framework IOKit \
	-lSystem -lpthread

BINDIR = /usr/libexec

.include <bsd.prog.mk>
