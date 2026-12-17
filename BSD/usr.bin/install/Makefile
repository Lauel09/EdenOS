SUBDIR =
PROG = xinstall
SRCS = install.c
MAN =
MK_WERROR = no

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/install
	chmod 755 ${SYSROOT_DIR}/usr/bin/install

.include <bsd.prog.mk>
