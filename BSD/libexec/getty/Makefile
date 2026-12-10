# getty(8) for ravynOS.  FreeBSD source, linked against libSystem: login_tty()
# lives in libc here, so the FreeBSD libutil dependency is gone.  Started by
# launchd from com.apple.getty.plist (multi-user console login).
SUBDIR =
MK_WERROR = no

PROG=	getty
SRCS=	main.c init.c subr.c chat.c
MAN=
WFORMAT=0

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/libexec ${SYSROOT_DIR}/private/etc \
		${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${PROG} ${SYSROOT_DIR}/usr/libexec/
	cp -f ${.CURDIR}/gettytab ${SYSROOT_DIR}/private/etc/gettytab
	cp -f ${.CURDIR}/com.apple.getty.plist \
		${SYSROOT_DIR}/System/Library/LaunchDaemons/
	# Y5: login-session LaunchAgent loader (BSD/libexec/ravyn-loadagents).
	# BSD/Makefile builds libexec/getty via this target, so install it here
	# as well; the login profiles call it once per UID per boot.
	cp -f ${.CURDIR}/../ravyn-loadagents \
		${SYSROOT_DIR}/usr/libexec/ravyn-loadagents
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/ravyn-loadagents
	# A5: Apple-shaped per-user /var/folders layout and TMPDIR source.
	cp -f ${.CURDIR}/../ravyn-userdirs \
		${SYSROOT_DIR}/usr/libexec/ravyn-userdirs
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/ravyn-userdirs

.include <bsd.prog.mk>
