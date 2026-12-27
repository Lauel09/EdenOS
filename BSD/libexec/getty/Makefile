# getty(8) for ravynOS.  FreeBSD source, linked against libSystem: login_tty()
# lives in libc here, so the FreeBSD libutil dependency is gone.  Started by
# launchd from com.apple.getty.plist (multi-user console login).
SUBDIR =
MK_WERROR = no

PROG=	getty
SRCS=	main.c init.c subr.c chat.c
MAN=
WFORMAT=0

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/libexec ${SYSROOT_DIR}/private/etc \
		${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/libexec/
	cp -f ${.CURDIR}/gettytab ${SYSROOT_DIR}/private/etc/gettytab
	cp -f ${.CURDIR}/com.apple.getty.plist \
		${SYSROOT_DIR}/System/Library/LaunchDaemons/
	# Y5: login-session LaunchAgent loader (BSD/libexec/eden-loadagents).
	# BSD/Makefile builds libexec/getty via this target, so install it here
	# as well; the login profiles call it once per UID per boot.
	cp -f ${.CURDIR}/../eden-loadagents \
		${SYSROOT_DIR}/usr/libexec/eden-loadagents
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/eden-loadagents
	# A5/C63: Apple-shaped per-user /var/folders layout and TMPDIR source.
	# Built from C so every component is validated with lstat() and ownership.
	${CC} ${CFLAGS} ${LDFLAGS} ${.CURDIR}/../eden-userdirs.c \
		-o ${SYSROOT_DIR}/usr/libexec/eden-userdirs
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/eden-userdirs
	cp -f ${.CURDIR}/../eden-userdirs.plist \
		${SYSROOT_DIR}/System/Library/LaunchDaemons/org.eden.userdirs.plist

.include <bsd.prog.mk>
