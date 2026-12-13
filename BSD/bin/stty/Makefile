PACKAGE=runtime
PROG=	stty
SRCS=	cchar.c gfmt.c key.c modes.c print.c stty.c util.c

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/bin
	cp -f ${PROG} ${SYSROOT_DIR}/bin/

.include <bsd.prog.mk>
