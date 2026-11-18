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

.include <bsd.prog.mk>
