PROG = kill
MAN = kill.1
SUBDIR =

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/bin ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
	cp -f ${PROG} ${SYSROOT_DIR}/bin/

.include <bsd.prog.mk>
