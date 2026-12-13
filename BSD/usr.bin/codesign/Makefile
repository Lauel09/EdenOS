MK_WERROR = no
PROG = codesign
SRCS = codesign.c
MAN =		# no man page shipped in this tree

all: ${PROG} copyprog

${.OBJDIR}/${PROG}:
	mkdir -p ${.TARGET:H}

${PROG}: ${.OBJDIR}/${PROG}

install: ${PROG}

copyprog: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${.OBJDIR}/${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
