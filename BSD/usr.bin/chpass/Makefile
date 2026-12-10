# chpass(1) / chsh(1): change a user's login shell.  There is no directory
# service in the guest, so this edits /etc/master.passwd and /etc/passwd
# directly (no pwd_mkdb, no OpenDirectory).  chsh is a link to chpass.
#
# The program must be setuid root.  The sysroot copy below chmod's it 4755,
# but tools/xnu-boot.sh stages usr/bin with a plain `cp -RP` into a directory
# image, so whatever builds the guest filesystem has to keep (or re-apply)
# mode 4755 and owner root on /usr/bin/chpass.
SUBDIR =
MK_WERROR = no

PROG=	chpass
SRCS=	chpass.c
MAN=

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
	chmod 4755 ${SYSROOT_DIR}/usr/bin/${PROG}
	ln -f ${SYSROOT_DIR}/usr/bin/${PROG} ${SYSROOT_DIR}/usr/bin/chsh

.include <bsd.prog.mk>
