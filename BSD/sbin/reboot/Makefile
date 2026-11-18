SUBDIR =
MK_WERROR = no

PROG = reboot
SRCS = reboot.c
MAN =

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/
	ln -f ${SYSROOT_DIR}/sbin/reboot ${SYSROOT_DIR}/sbin/halt
	ln -f ${SYSROOT_DIR}/sbin/reboot ${SYSROOT_DIR}/sbin/poweroff

.include <bsd.prog.mk>
