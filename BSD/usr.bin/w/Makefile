PROG = w
SRCS = fmt.c pr_time.c proc_compare.c w.c
MAN = uptime.1 w.1
LINKS = ${BINDIR}/w ${BINDIR}/uptime

CSTD = c99
CFLAGS += -DHAVE_UTMPX=1 -I${.CURDIR}/../../lib/libutil -I${EDEN_SDKROOT}/usr/include/arpa
LDADD += -lresolv

.include <bsd.prog.mk>

