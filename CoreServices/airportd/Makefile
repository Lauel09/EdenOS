# SPDX-License-Identifier: MPL-2.0
MK_WERROR = no
PROG = airportd
SRCS = main.c wpa_crypto.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -std=c11 -O2 -Wall -Wextra \
	-I${.CURDIR} \
	-I${.CURDIR}/../../Kernel/Extensions/IO80211Family
LDFLAGS += --sysroot=${EDEN_SDKROOT} -lSystem -lpthread

BINDIR = /usr/libexec

.include <bsd.prog.mk>
