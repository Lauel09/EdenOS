.include <src.opts.mk>

PROG=	hexdump
SRCS=	conv.c display.c hexdump.c hexsyntax.c odsyntax.c parse.c
MAN=	hexdump.1 od.1
MLINKS=	hexdump.1 hd.1
LINKS=	${BINDIR}/hexdump ${BINDIR}/od
LINKS+=	${BINDIR}/hexdump ${BINDIR}/hd

HAS_TESTS=
SUBDIR.${MK_TESTS}+= tests

# Apple installs hexdump(1) together with its od(1)/hd(1) links.  The links are
# declared above but were never copied into the private sysroot, so `od` was
# missing from the guest even though hexdump built.  Copy all three names.
all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/hexdump
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/od
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/hd

.include <bsd.prog.mk>
