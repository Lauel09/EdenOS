SUBDIR = lib
SUBDIR += bin
SUBDIR += sbin
SUBDIR += usr.bin  # W3 userland sprint: explicit core set in BSD/usr.bin/Makefile
# SUBDIR += usr.sbin # deferred for single-user shell milestone

# Multi-user console: FreeBSD getty(8) + login(1) and the launchd job that
# starts getty on /dev/console.  Not in SUBDIR (libexec/usr.bin are mostly
# unbuildable here), but every BSD build needs them.
all: consolelogin
consolelogin:
	${MAKE} -C ${.CURDIR}/libexec/getty all
	${MAKE} -C ${.CURDIR}/usr.bin/login all

.include <bsd.subdir.mk>
