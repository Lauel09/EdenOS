.include <src.opts.mk>

PROG=	cmp
SRCS=	cmp.c link.c misc.c regular.c special.c

MAN=
LDADD+= -L${SYSROOT_DIR}/usr/lib -lutil
CFLAGS+= -I${ROOT_SOURCE_DIR}/BSD/lib/libutil

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
