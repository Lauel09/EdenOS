# who(1): NetBSD who on libSystem's utmpx.
SUBDIR =
MK_WERROR = no

PROG = who
SRCS = utmpentry.c who.c
MAN =

CSTD = gnu17
CFLAGS += -DSUPPORT_UTMPX -I${.CURDIR} \
	--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS += --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
