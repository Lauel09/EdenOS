PACKAGE=	mandoc

SCRIPTS= man.sh
# World install: man.sh dispatches on $0, so link all the front-ends to it.
LINKS=	${BINDIR}/man.sh ${BINDIR}/man \
        ${BINDIR}/man.sh ${BINDIR}/manpath \
        ${BINDIR}/man.sh ${BINDIR}/apropos \
        ${BINDIR}/man.sh ${BINDIR}/whatis

MAN=	man.1 manpath.1 man.conf.5

# A9: install man(1) (the shell wrapper) and its mandoc(1) renderer into the
# private sysroot, together with the tool man pages it renders.
all: to-sysroot

to-sysroot:
	mkdir -p ${SYSROOT_DIR}/usr/bin ${SYSROOT_DIR}/usr/share/man/man1 \
	         ${SYSROOT_DIR}/usr/local/bin/man1
	cp -f ${.CURDIR}/man.sh ${SYSROOT_DIR}/usr/bin/man
	chmod 755 ${SYSROOT_DIR}/usr/bin/man
	# B3: overstrike stripper for plain-text pagers (MANPAGER=cat).
	cp -f ${.CURDIR}/strip-bs.sh ${SYSROOT_DIR}/usr/bin/man-strip-bs
	chmod 755 ${SYSROOT_DIR}/usr/bin/man-strip-bs
	ln -sf man ${SYSROOT_DIR}/usr/bin/manpath
	ln -sf man ${SYSROOT_DIR}/usr/bin/apropos
	ln -sf man ${SYSROOT_DIR}/usr/bin/whatis
	cp -f ${.CURDIR}/pages/ls.1 ${SYSROOT_DIR}/usr/share/man/man1/ls.1
	# usr/share/man is not staged into the boot root.img; usr/local/bin is,
	# so mirror the page there for in-guest use with MANPATH=/usr/local/bin.
	cp -f ${.CURDIR}/pages/ls.1 ${SYSROOT_DIR}/usr/local/bin/man1/ls.1

.include <bsd.prog.mk>
