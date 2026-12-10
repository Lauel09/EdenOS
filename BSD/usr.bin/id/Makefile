PROG = id
# open_directory.c needs the OpenDirectory framework, which is not part of
# the sysroot; id.c itself uses only getpwuid()/getgrent() (Apple: shell_cmds).
SRCS = id.c

LINKS = ${BINDIR}/id ${BINDIR}/groups
LINKS += ${BINDIR}/id ${BINDIR}/whoami

MAN=   id.1 groups.1 whoami.1

# Apple installs groups(1)/whoami(1) as links to id(1) (host probe).
all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
	ln -sf id ${SYSROOT_DIR}/usr/bin/groups
	ln -sf id ${SYSROOT_DIR}/usr/bin/whoami

.include <bsd.prog.mk>

