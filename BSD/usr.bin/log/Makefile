# SPDX-License-Identifier: MPL-2.0
PROG = log
SRCS = log.c elog_reader.c
.PATH: ${.CURDIR}/../../../Frameworks/OSLog
MAN =

CFLAGS += -I${.CURDIR}/../../../Frameworks/OSLog \
          -I${.CURDIR}/../../../CoreServices/logd/c \
          -I${EDEN_SDKROOT}/usr/include
LDFLAGS += -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib
LDADD = -lsqlite3 -lzstd

.include <bsd.prog.mk>
