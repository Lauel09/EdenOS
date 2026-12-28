SUBDIR = lib
SUBDIR += bin
SUBDIR += sbin
SUBDIR += usr.bin  # W3 userland sprint: explicit core set in BSD/usr.bin/Makefile
SUBDIR += usr.sbin  # X1: sysctl (Apple-faithful names/formats)

# Multi-user console: FreeBSD getty(8) + login(1) and the launchd job that
# starts getty on /dev/console.  Not in SUBDIR (libexec/usr.bin are mostly
# unbuildable here), but every BSD build needs them.
all: consolelogin pathhelper wallpaperhelper
consolelogin:
	${MAKE} -C ${.CURDIR}/libexec/getty all
	${MAKE} -C ${.CURDIR}/usr.bin/login all
	${MAKE} -C ${.CURDIR}/usr.bin/su all
# E8: /usr/libexec/path_helper + /etc/paths{,.d} for Apple-faithful login PATH.
pathhelper:
	${MAKE} -C ${.CURDIR}/libexec/path_helper all
# #150: unprivileged wallpaper decoder used by SkyLightServer.
wallpaperhelper:
	${MAKE} -C ${.CURDIR}/libexec/eden-wallpaper all

.include <bsd.subdir.mk>
