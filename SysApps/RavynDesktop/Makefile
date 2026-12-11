.include <src.opts.mk>

PROG=	ravyndesk
SRCS=	ravyndesk.c
NOMAN=

all:

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${.CURDIR}/org.ravyn.desktop.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
